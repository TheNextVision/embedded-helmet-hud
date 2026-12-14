#!/usr/bin/env python3
"""Generate the C++ and Design Lab copies of the mode-switch contract.

The JSON file is the only source of truth. Both the firmware and the standalone
Design Lab read generated output from this script, and `--check` fails when a
generated file is stale.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src" / "mask" / "hud" / "hud_switch_contract.json"
HEADER = ROOT / "src" / "mask" / "hud" / "hud_switch_contract.hpp"
LAB = ROOT / "docs" / "hud-design-lab.html"

MODE_ORDER = ["mark46", "combat", "flight", "radar", "diag", "stealth", "mark2", "mark3", "mark42"]
BEGIN = "// BEGIN GENERATED: hud_switch_contract"
END = "// END GENERATED: hud_switch_contract"


def f(value: float) -> str:
    text = repr(float(value))
    if "e" in text or "E" in text:
        text = format(float(value), ".17g")
    if "." not in text:
        text += ".0"
    return text + "f"


def _check_old(name: str, obj: dict) -> None:
    for key in (
        "start", "end", "max_yaw", "bend_end",
        "max_blur_px", "blur_start", "blur_end",
        "max_vbloom_opa", "vbloom_start", "vbloom_end",
        "max_chroma_px", "chroma_start", "chroma_end",
        "fade_start", "fade_end",
    ):
        if key not in obj:
            raise ValueError(f"missing {name}.{key}")
    if not 0 <= obj["start"] < obj["end"] <= 1:
        raise ValueError(f"{name} range is invalid")
    if not 0 <= obj["fade_start"] < obj["fade_end"] <= 1:
        raise ValueError(f"{name} fade range is invalid")
    if obj["max_blur_px"] < 0 or obj["max_chroma_px"] < 0:
        raise ValueError(f"{name} blur/chroma must be non-negative")
    if not 0 <= obj["max_vbloom_opa"] <= 255:
        raise ValueError(f"{name}.max_vbloom_opa must be in 0..255")


def _check_new_whip(name: str, obj: dict) -> None:
    for key in (
        "start", "end", "max_yaw", "overshoot_start", "overshoot_rad",
        "bend_yaw_norm", "max_blur_px", "max_vbloom_opa", "max_chroma_px",
        "fade_start", "fade_end", "flash_start", "flash_end", "flash_max_opa",
        "asm_start", "asm_end",
    ):
        if key not in obj:
            raise ValueError(f"missing {name}.{key}")
    if not 0 <= obj["start"] < obj["end"] <= 1:
        raise ValueError(f"{name} range is invalid")
    if not 0 <= obj["fade_start"] < obj["fade_end"] <= 1:
        raise ValueError(f"{name} fade range is invalid")
    if not 0 <= obj["flash_start"] < obj["flash_end"] <= 1:
        raise ValueError(f"{name} flash range is invalid")
    if not 0 <= obj["asm_start"] < obj["asm_end"] <= 1:
        raise ValueError(f"{name} asm range is invalid")
    if obj["bend_yaw_norm"] <= 0:
        raise ValueError(f"{name}.bend_yaw_norm must be positive")
    if not 0 <= obj["max_vbloom_opa"] <= 255 or not 0 <= obj["flash_max_opa"] <= 255:
        raise ValueError(f"{name} opacities must be in 0..255")


def load() -> dict:
    data = json.loads(SOURCE.read_text(encoding="utf-8"))
    required = [
        "total_ms", "banner_ms", "settle_u", "cylinder",
        "old_outer", "old_center", "tick_rib", "ribbons",
        "new_center", "new_flank", "new_periph", "accents",
    ]
    missing = [key for key in required if key not in data]
    if missing:
        raise ValueError(f"missing contract keys: {', '.join(missing)}")
    if data["total_ms"] <= 0:
        raise ValueError("total_ms must be positive")
    if not 0 < data["banner_ms"] < data["total_ms"]:
        raise ValueError("banner_ms must be inside the transition")
    if not 0.5 <= data["settle_u"] <= 1.0:
        raise ValueError("settle_u must be in 0.5..1.0")

    cyl = data["cylinder"]
    for key in ("radius_px", "max_alpha", "y_bow", "edge_fade"):
        if key not in cyl:
            raise ValueError(f"missing cylinder.{key}")
    if cyl["radius_px"] <= 0 or cyl["max_alpha"] <= 0:
        raise ValueError("cylinder radius and max_alpha must be positive")

    _check_old("old_outer", data["old_outer"])
    _check_old("old_center", data["old_center"])

    rib = data["tick_rib"]
    for key in ("start", "end", "primary_end", "sec_start", "max_angle"):
        if key not in rib:
            raise ValueError(f"missing tick_rib.{key}")
    if not 0 <= rib["start"] < rib["end"] <= 1:
        raise ValueError("tick_rib range is invalid")
    if not rib["start"] < rib["primary_end"] <= rib["end"]:
        raise ValueError("tick_rib.primary_end is invalid")
    if not rib["start"] <= rib["sec_start"] < rib["end"]:
        raise ValueError("tick_rib.sec_start is invalid")
    if rib["max_angle"] <= 0:
        raise ValueError("tick_rib.max_angle must be positive")

    rb = data["ribbons"]
    for key in ("start", "end", "wash_start", "wash_end", "lines"):
        if key not in rb:
            raise ValueError(f"missing ribbons.{key}")
    if not 0 <= rb["start"] < rb["end"] <= 1:
        raise ValueError("ribbons range is invalid")
    if not 0 <= rb["wash_start"] < rb["wash_end"] <= 1:
        raise ValueError("ribbons wash range is invalid")
    if not isinstance(rb["lines"], list) or len(rb["lines"]) == 0:
        raise ValueError("ribbons.lines must be a non-empty list")
    for idx, line in enumerate(rb["lines"]):
        for key in ("y", "half_h", "delay", "len", "alpha"):
            if key not in line:
                raise ValueError(f"missing ribbons.lines[{idx}].{key}")
        if line["half_h"] <= 0 or line["len"] <= 0 or not 0 <= line["alpha"] <= 255:
            raise ValueError(f"ribbons.lines[{idx}] has invalid dimensions or alpha")

    _check_new_whip("new_center", data["new_center"])
    _check_new_whip("new_flank", data["new_flank"])

    np = data["new_periph"]
    for key in (
        "start", "end", "max_yaw", "bend_yaw_norm",
        "max_blur_px", "max_vbloom_opa", "max_chroma_px",
        "fade_start", "fade_end", "flicker_start", "flicker_end",
        "flash_start", "flash_end", "flash_max_opa", "top_end",
    ):
        if key not in np:
            raise ValueError(f"missing new_periph.{key}")
    if not 0 <= np["start"] < np["end"] <= 1:
        raise ValueError("new_periph range is invalid")
    if not 0 <= np["fade_start"] < np["fade_end"] <= 1:
        raise ValueError("new_periph fade range is invalid")
    if not 0 <= np["flicker_start"] < np["flicker_end"] <= 1:
        raise ValueError("new_periph flicker range is invalid")
    if not 0 <= np["flash_start"] < np["flash_end"] <= 1:
        raise ValueError("new_periph flash range is invalid")
    if not np["start"] < np["top_end"] <= 1:
        raise ValueError("new_periph.top_end is invalid")

    accents = data["accents"]
    if list(accents.keys()) != MODE_ORDER:
        raise ValueError("accents must follow HudMode order: " + ", ".join(MODE_ORDER))
    for value in accents.values():
        if not re.fullmatch(r"#[0-9A-Fa-f]{6}", value):
            raise ValueError(f"invalid accent colour: {value}")
    return data


def _emit_old(lines: list[str], prefix: str, obj: dict) -> None:
    lines += [
        f"constexpr float k{prefix}Start = {f(obj['start'])};",
        f"constexpr float k{prefix}End = {f(obj['end'])};",
        f"constexpr float k{prefix}MaxYaw = {f(obj['max_yaw'])};",
        f"constexpr float k{prefix}BendEnd = {f(obj['bend_end'])};",
        f"constexpr int k{prefix}MaxBlurPx = {int(obj['max_blur_px'])};",
        f"constexpr float k{prefix}BlurStart = {f(obj['blur_start'])};",
        f"constexpr float k{prefix}BlurEnd = {f(obj['blur_end'])};",
        f"constexpr int k{prefix}MaxVBloomOpa = {int(obj['max_vbloom_opa'])};",
        f"constexpr float k{prefix}VBloomStart = {f(obj['vbloom_start'])};",
        f"constexpr float k{prefix}VBloomEnd = {f(obj['vbloom_end'])};",
        f"constexpr int k{prefix}MaxChromaPx = {int(obj['max_chroma_px'])};",
        f"constexpr float k{prefix}ChromaStart = {f(obj['chroma_start'])};",
        f"constexpr float k{prefix}ChromaEnd = {f(obj['chroma_end'])};",
        f"constexpr float k{prefix}FadeStart = {f(obj['fade_start'])};",
        f"constexpr float k{prefix}FadeEnd = {f(obj['fade_end'])};",
        "",
    ]


def _emit_new_whip(lines: list[str], prefix: str, obj: dict) -> None:
    lines += [
        f"constexpr float k{prefix}Start = {f(obj['start'])};",
        f"constexpr float k{prefix}End = {f(obj['end'])};",
        f"constexpr float k{prefix}MaxYaw = {f(obj['max_yaw'])};",
        f"constexpr float k{prefix}OvershootStart = {f(obj['overshoot_start'])};",
        f"constexpr float k{prefix}OvershootRad = {f(obj['overshoot_rad'])};",
        f"constexpr float k{prefix}BendYawNorm = {f(obj['bend_yaw_norm'])};",
        f"constexpr int k{prefix}MaxBlurPx = {int(obj['max_blur_px'])};",
        f"constexpr int k{prefix}MaxVBloomOpa = {int(obj['max_vbloom_opa'])};",
        f"constexpr int k{prefix}MaxChromaPx = {int(obj['max_chroma_px'])};",
        f"constexpr float k{prefix}FadeStart = {f(obj['fade_start'])};",
        f"constexpr float k{prefix}FadeEnd = {f(obj['fade_end'])};",
        f"constexpr float k{prefix}FlashStart = {f(obj['flash_start'])};",
        f"constexpr float k{prefix}FlashEnd = {f(obj['flash_end'])};",
        f"constexpr int k{prefix}FlashMaxOpa = {int(obj['flash_max_opa'])};",
        f"constexpr float k{prefix}AsmStart = {f(obj['asm_start'])};",
        f"constexpr float k{prefix}AsmEnd = {f(obj['asm_end'])};",
        "",
    ]


def header_text(data: dict) -> str:
    cyl = data["cylinder"]
    rib = data["tick_rib"]
    rb = data["ribbons"]
    np = data["new_periph"]

    lines = [
        "// Generated by scripts/hud_switch_contract.py from",
        "// src/mask/hud/hud_switch_contract.json. Do not edit by hand.",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace hud_switch {",
        f"constexpr uint32_t kTotalMs = {data['total_ms']}U;",
        f"constexpr uint32_t kBannerMs = {data['banner_ms']}U;",
        f"constexpr float kSettleU = {f(data['settle_u'])};",
        "",
        f"constexpr float kCylRadiusPx = {f(cyl['radius_px'])};",
        f"constexpr float kCylMaxAlpha = {f(cyl['max_alpha'])};",
        f"constexpr float kCylYBow = {f(cyl['y_bow'])};",
        f"constexpr float kCylEdgeFade = {f(cyl['edge_fade'])};",
        "",
        "// Normalized curves use u = elapsed / kTotalMs.",
    ]
    _emit_old(lines, "OldOuter", data["old_outer"])
    _emit_old(lines, "OldCenter", data["old_center"])
    lines += [
        f"constexpr float kRibStart = {f(rib['start'])};",
        f"constexpr float kRibEnd = {f(rib['end'])};",
        f"constexpr float kRibPrimaryEnd = {f(rib['primary_end'])};",
        f"constexpr float kRibSecStart = {f(rib['sec_start'])};",
        f"constexpr float kRibMaxAngle = {f(rib['max_angle'])};",
        "",
        f"constexpr float kRibbonStart = {f(rb['start'])};",
        f"constexpr float kRibbonEnd = {f(rb['end'])};",
        f"constexpr float kRibbonWashStart = {f(rb['wash_start'])};",
        f"constexpr float kRibbonWashEnd = {f(rb['wash_end'])};",
        "struct RibbonSpec {",
        "    int y;",
        "    int half_h;",
        "    float delay;",
        "    int len;",
        "    uint8_t alpha;",
        "};",
        "constexpr RibbonSpec kRibbons[] = {",
    ]
    for line in rb["lines"]:
        lines.append(
            f"    {{{int(line['y'])}, {int(line['half_h'])}, {f(line['delay'])}, "
            f"{int(line['len'])}, {int(line['alpha'])}U}},"
        )
    lines += [
        "};",
        "constexpr size_t kRibbonCount = sizeof(kRibbons) / sizeof(kRibbons[0]);",
        "",
    ]
    _emit_new_whip(lines, "NewCenter", data["new_center"])
    _emit_new_whip(lines, "NewFlank", data["new_flank"])
    lines += [
        f"constexpr float kNewPeriphStart = {f(np['start'])};",
        f"constexpr float kNewPeriphEnd = {f(np['end'])};",
        f"constexpr float kNewPeriphMaxYaw = {f(np['max_yaw'])};",
        f"constexpr float kNewPeriphBendYawNorm = {f(np['bend_yaw_norm'])};",
        f"constexpr int kNewPeriphMaxBlurPx = {int(np['max_blur_px'])};",
        f"constexpr int kNewPeriphMaxVBloomOpa = {int(np['max_vbloom_opa'])};",
        f"constexpr int kNewPeriphMaxChromaPx = {int(np['max_chroma_px'])};",
        f"constexpr float kNewPeriphFadeStart = {f(np['fade_start'])};",
        f"constexpr float kNewPeriphFadeEnd = {f(np['fade_end'])};",
        f"constexpr float kNewPeriphFlickerStart = {f(np['flicker_start'])};",
        f"constexpr float kNewPeriphFlickerEnd = {f(np['flicker_end'])};",
        f"constexpr float kNewPeriphFlashStart = {f(np['flash_start'])};",
        f"constexpr float kNewPeriphFlashEnd = {f(np['flash_end'])};",
        f"constexpr int kNewPeriphFlashMaxOpa = {int(np['flash_max_opa'])};",
        f"constexpr float kNewPeriphTopEnd = {f(np['top_end'])};",
        "",
        "// HudMode order: Mark46, Combat, Flight, Radar, SuitCore3D, Stealth, Mark2, Mark3, Mark42.",
        "constexpr uint32_t kAccentRgb[] = {",
    ]
    for mode in MODE_ORDER:
        lines.append(f"    0x{data['accents'][mode][1:].upper()}U, // {mode}")
    lines += [
        "};",
        "constexpr size_t kAccentCount = sizeof(kAccentRgb) / sizeof(kAccentRgb[0]);",
        "} // namespace hud_switch",
        "",
    ]
    return "\n".join(lines)


def js_text(data: dict) -> str:
    body = json.dumps(data, indent=2, ensure_ascii=True)
    return (
        "  " + BEGIN + "\n"
        "  // Generated by scripts/hud_switch_contract.py from\n"
        "  // src/mask/hud/hud_switch_contract.json. Do not edit by hand.\n"
        "  const HUD_SWITCH = Object.freeze(" + body.replace("\n", "\n  ") + ");\n"
        "  " + END + "\n"
    )


def lab_text(html: str, data: dict) -> str:
    pattern = re.compile(
        r"^  " + re.escape(BEGIN) + r".*?^  " + re.escape(END) + r"\n",
        re.MULTILINE | re.DOTALL,
    )
    if not pattern.search(html):
        raise ValueError("Design Lab generated-contract markers are missing")
    return pattern.sub(lambda _match: js_text(data), html, count=1)


def check(path: Path, expected: str) -> bool:
    actual = path.read_bytes().decode("utf-8")
    if actual == expected:
        return True
    print(f"stale generated file: {path.relative_to(ROOT)}", file=sys.stderr)
    return False


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true",
                        help="verify generated files instead of writing them")
    args = parser.parse_args()
    data = load()
    header = header_text(data)
    html = LAB.read_bytes().decode("utf-8")
    lab = lab_text(html, data)
    if args.check:
        ok = check(HEADER, header)
        ok = check(LAB, lab) and ok
        return 0 if ok else 1
    HEADER.write_bytes(header.encode("utf-8"))
    LAB.write_bytes(lab.encode("utf-8"))
    print(f"wrote {HEADER.relative_to(ROOT)} and updated the Design Lab contract")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
