#!/usr/bin/env python3
"""Generate an airy Altium/KiCad-style engineering schematic (SVG) and the
synchronized interactive HTML soldering workbench for the Iron Man mask.

Outputs:
  - assets/wiring/esp32s3-mask-complete-wiring.svg
  - docs/mask-wiring-diagram.html
"""

from __future__ import annotations

import html
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_SVG = ROOT / "assets" / "wiring" / "esp32s3-mask-complete-wiring.svg"
PHYS_SVG = ROOT / "assets" / "wiring" / "esp32s3-mask-physical-wiring.svg"
OUT_HTML = ROOT / "docs" / "mask-wiring-diagram.html"

W = 2800
H = 1980

# Classic Altium / EDA schematic colors
C_PAPER = "#FFFFFF"
C_GRID = "#EEF2F7"
C_BORDER = "#334155"
C_BODY_FILL = "#FFFDF0"
C_BODY_STROKE = "#840000"   # Classic Altium dark maroon
C_REF = "#840000"           # Designators (U1, R1, C1, Q1)
C_VAL = "#0F172A"           # Values (10k, 100nF, AO3400)
C_WIRE = "#004B8D"          # Classic schematic blue
C_PWR = "#C81E1E"           # +3.3V power rail
C_GND = "#1E293B"           # GND
C_PORT_BG = "#ECFDF5"       # Net port fill
C_PORT_STROKE = "#047857"   # Net port outline
C_MUTED = "#475569"
C_SUB = "#64748B"

WIRE_STYLES = {
    "red": {"stroke": "#DC2626", "inner": None, "text": "#DC2626", "port_bg": "#FEE2E2", "port_stroke": "#DC2626", "port_txt": "#DC2626"},
    "black": {"stroke": "#1E293B", "inner": None, "text": "#1E293B", "port_bg": "#F1F5F9", "port_stroke": "#1E293B", "port_txt": "#1E293B"},
    "green": {"stroke": "#16A34A", "inner": None, "text": "#15803D", "port_bg": "#DCFCE7", "port_stroke": "#16A34A", "port_txt": "#15803D"},
    "blue": {"stroke": "#2563EB", "inner": None, "text": "#2563EB", "port_bg": "#DBEAFE", "port_stroke": "#2563EB", "port_txt": "#1D4ED8"},
    "lightblue": {"stroke": "#0284C7", "inner": "#38BDF8", "text": "#0284C7", "port_bg": "#E0F2FE", "port_stroke": "#0284C7", "port_txt": "#0284C7"},
    "yellow": {"stroke": "#A16207", "inner": "#FACC15", "text": "#A16207", "port_bg": "#FEF9C3", "port_stroke": "#A16207", "port_txt": "#A16207"},
    "white": {"stroke": "#475569", "inner": "#F8FAFC", "text": "#334155", "port_bg": "#F8FAFC", "port_stroke": "#475569", "port_txt": "#334155"},
}


def esc(text: str) -> str:
    return html.escape(str(text), quote=True)


class EdaSvg:
    def __init__(self) -> None:
        self.parts: list[str] = []

    def raw(self, s: str) -> None:
        self.parts.append(s)

    def open_g(
        self,
        group_id: str | None = None,
        data_group: str | None = None,
        data_item: str | None = None,
        cls: str | None = None,
    ) -> None:
        attrs = []
        if group_id:
            attrs.append(f'id="{esc(group_id)}"')
        if data_group:
            attrs.append(f'data-group="{esc(data_group)}"')
        if data_item:
            attrs.append(f'data-item="{esc(data_item)}"')
        if cls:
            attrs.append(f'class="{esc(cls)}"')
        self.parts.append(f'<g {" ".join(attrs)}>')

    def close_g(self) -> None:
        self.parts.append("</g>")

    def rect(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        fill: str = "none",
        stroke: str = "none",
        sw: float = 1.5,
        rx: float = 0,
        dash: str | None = None,
    ) -> None:
        d = f' stroke-dasharray="{dash}"' if dash else ""
        r = f' rx="{rx}"' if rx else ""
        self.parts.append(
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{r}{d}/>'
        )

    def line(
        self,
        x1: float,
        y1: float,
        x2: float,
        y2: float,
        stroke: str = C_WIRE,
        sw: float = 2.4,
        dash: str | None = None,
        hit: bool = False,
    ) -> None:
        d = f' stroke-dasharray="{dash}"' if dash else ""
        if hit:
            self.parts.append(
                f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="transparent" stroke-width="16" stroke-linecap="round"/>'
            )
        self.parts.append(
            f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{stroke}" stroke-width="{sw}" stroke-linecap="round"{d}/>'
        )

    def wire_line(
        self,
        x1: float,
        y1: float,
        x2: float,
        y2: float,
        kind: str,
        sw: float = 2.6,
        hit: bool = False,
    ) -> None:
        st = WIRE_STYLES[kind]
        if hit:
            self.parts.append(
                f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="transparent" stroke-width="16" stroke-linecap="round"/>'
            )
        if st["inner"]:
            self.parts.append(
                f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{st["stroke"]}" stroke-width="{sw + 1.0}" stroke-linecap="round"/>'
            )
            self.parts.append(
                f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{st["inner"]}" stroke-width="{max(1.4, sw - 0.9)}" stroke-linecap="round"/>'
            )
        else:
            self.parts.append(
                f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{st["stroke"]}" stroke-width="{sw}" stroke-linecap="round"/>'
            )

    def polyline(
        self,
        pts: list[tuple[float, float]],
        stroke: str = C_WIRE,
        sw: float = 2.4,
        fill: str = "none",
        dash: str | None = None,
        hit: bool = False,
    ) -> None:
        p = " ".join(f"{x},{y}" for x, y in pts)
        d = f' stroke-dasharray="{dash}"' if dash else ""
        if hit:
            self.parts.append(
                f'<polyline points="{p}" fill="none" stroke="transparent" stroke-width="16" stroke-linejoin="round" stroke-linecap="round"/>'
            )
        self.parts.append(
            f'<polyline points="{p}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" stroke-linecap="round"{d}/>'
        )

    def circle(self, cx: float, cy: float, r: float, fill: str = C_WIRE, stroke: str = "none", sw: float = 1.5) -> None:
        self.parts.append(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')

    def text(
        self,
        x: float,
        y: float,
        txt: str,
        size: float = 14,
        fill: str = C_VAL,
        weight: str = "400",
        anchor: str = "start",
        mono: bool = False,
    ) -> None:
        ff = "Consolas, 'Cascadia Mono', 'Courier New', monospace" if mono else "'Segoe UI', Arial, sans-serif"
        self.parts.append(
            f'<text x="{x}" y="{y}" font-family="{ff}" font-size="{size}" font-weight="{weight}" fill="{fill}" text-anchor="{anchor}">{esc(txt)}</text>'
        )

    def net_label(self, x: float, y: float, txt: str, color: str = C_WIRE, anchor: str = "start") -> None:
        self.text(x, y - 6, txt, size=12.5, fill=color, weight="700", anchor=anchor, mono=True)

    def section_title(self, x: float, y: float, txt: str) -> None:
        self.text(x, y, txt, size=16, fill=C_BORDER, weight="800")
        self.line(x, y + 6, x + 280, y + 6, stroke="#CBD5E1", sw=1.5)

    def pwr_bar(self, cx: float, cy: float, label: str = "+3,3V") -> None:
        self.line(cx, cy, cx, cy - 16, stroke=C_PWR, sw=2.6)
        self.line(cx - 15, cy - 16, cx + 15, cy - 16, stroke=C_PWR, sw=3.2)
        self.text(cx, cy - 22, label, size=12.5, fill=C_PWR, weight="800", anchor="middle", mono=True)

    def gnd_bar(self, cx: float, cy: float, label: str = "GND") -> None:
        self.line(cx, cy, cx, cy + 12, stroke=C_GND, sw=2.4)
        self.line(cx - 15, cy + 12, cx + 15, cy + 12, stroke=C_GND, sw=2.8)
        self.line(cx - 10, cy + 18, cx + 10, cy + 18, stroke=C_GND, sw=2.4)
        self.line(cx - 4.5, cy + 24, cx + 4.5, cy + 24, stroke=C_GND, sw=2.2)
        if label:
            self.text(cx, cy + 39, label, size=12, fill=C_GND, weight="800", anchor="middle", mono=True)

    def nc_mark(self, x: float, y: float, label: str = "NC") -> None:
        self.line(x - 6, y - 6, x + 6, y + 6, stroke="#DC2626", sw=2.2)
        self.line(x - 6, y + 6, x + 6, y - 6, stroke="#DC2626", sw=2.2)
        if label:
            self.text(x + 12, y + 4, label, size=11.5, fill="#DC2626", weight="700", mono=True)

    def net_port(
        self,
        x: float,
        y: float,
        name: str,
        direction: str = "right",
        color: str = C_PORT_STROKE,
        bg: str = C_PORT_BG,
        text_color: str | None = None,
    ) -> None:
        """Draw an Altium-style pointed net port. Tip sits at (x, y)."""
        w = max(86, len(name) * 9.5 + 24)
        h = 26
        if direction == "right":
            # Tip at x, body extends right to x + w
            pts = [(x, y), (x + 12, y - h / 2), (x + w, y - h / 2), (x + w, y + h / 2), (x + 12, y + h / 2)]
            tx = x + 16 + (w - 16) / 2
        else:
            # Tip at x, body extends left to x - w
            pts = [(x, y), (x - 12, y - h / 2), (x - w, y - h / 2), (x - w, y + h / 2), (x - 12, y + h / 2)]
            tx = x - 16 - (w - 16) / 2
        p = " ".join(f"{px},{py}" for px, py in pts)
        tcol = text_color or color
        self.raw(f'<polygon points="{p}" fill="{bg}" stroke="{color}" stroke-width="2"/>')
        self.text(tx, y + 4.5, name, size=12.5, fill=tcol, weight="800", anchor="middle", mono=True)

    def resistor_v(self, cx: float, cy: float, ref: str, val: str, sub: str = "", label_right: bool = True) -> None:
        self.line(cx, cy - 36, cx, cy - 22, stroke=C_BODY_STROKE, sw=2.2)
        self.rect(cx - 10, cy - 22, 20, 44, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.2, rx=2)
        self.line(cx, cy + 22, cx, cy + 36, stroke=C_BODY_STROKE, sw=2.2)
        tx = cx + 16 if label_right else cx - 16
        anc = "start" if label_right else "end"
        self.text(tx, cy - 6, ref, size=12.5, fill=C_REF, weight="800", anchor=anc, mono=True)
        self.text(tx, cy + 11, val, size=13, fill=C_VAL, weight="800", anchor=anc, mono=True)
        if sub:
            self.text(tx, cy + 26, sub, size=11, fill=C_MUTED, weight="600", anchor=anc, mono=True)

    def resistor_h(self, cx: float, cy: float, ref: str, val: str, sub: str = "", label_above: bool = True) -> None:
        self.line(cx - 38, cy, cx - 22, cy, stroke=C_BODY_STROKE, sw=2.2)
        self.rect(cx - 22, cy - 10, 44, 20, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.2, rx=2)
        self.line(cx + 22, cy, cx + 38, cy, stroke=C_BODY_STROKE, sw=2.2)
        if label_above:
            self.text(cx, cy - 28, ref, size=12.5, fill=C_REF, weight="800", anchor="middle", mono=True)
            self.text(cx, cy - 14, val, size=13, fill=C_VAL, weight="800", anchor="middle", mono=True)
        else:
            self.text(cx, cy + 25, ref, size=12.5, fill=C_REF, weight="800", anchor="middle", mono=True)
            self.text(cx, cy + 40, val, size=13, fill=C_VAL, weight="800", anchor="middle", mono=True)

    def cap_v(self, cx: float, cy: float, ref: str, val: str, polarized: bool = False, sub: str = "", label_right: bool = True) -> None:
        self.line(cx, cy - 30, cx, cy - 5, stroke=C_BODY_STROKE, sw=2.2)
        self.line(cx - 14, cy - 5, cx + 14, cy - 5, stroke=C_BODY_STROKE, sw=2.8)
        if polarized:
            self.text(cx - 16, cy - 9, "+", size=13, fill=C_PWR, weight="800", anchor="end", mono=True)
            self.raw(f'<path d="M {cx-14} {cy+7} Q {cx} {cy+1} {cx+14} {cy+7}" fill="none" stroke="{C_BODY_STROKE}" stroke-width="2.6"/>')
        else:
            self.line(cx - 14, cy + 5, cx + 14, cy + 5, stroke=C_BODY_STROKE, sw=2.8)
        self.line(cx, cy + 5, cx, cy + 30, stroke=C_BODY_STROKE, sw=2.2)
        tx = cx + 18 if label_right else cx - 18
        anc = "start" if label_right else "end"
        self.text(tx, cy - 6, ref, size=12.5, fill=C_REF, weight="800", anchor=anc, mono=True)
        self.text(tx, cy + 11, val, size=13, fill=C_VAL, weight="800", anchor=anc, mono=True)
        if sub:
            self.text(tx, cy + 26, sub, size=11, fill=C_MUTED, weight="600", anchor=anc, mono=True)

    def nmos_eda(self, cx: float, cy: float, ref: str, part: str = "AO3400") -> tuple[tuple[float, float], tuple[float, float], tuple[float, float]]:
        self.circle(cx + 2, cy, 26, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2)
        self.line(cx - 10, cy - 14, cx - 10, cy + 14, stroke=C_BODY_STROKE, sw=2.6)
        self.line(cx - 34, cy + 10, cx - 10, cy + 10, stroke=C_BODY_STROKE, sw=2.4)
        self.line(cx - 2, cy - 15, cx - 2, cy - 6, stroke=C_BODY_STROKE, sw=2.6)
        self.line(cx - 2, cy - 3, cx - 2, cy + 4, stroke=C_BODY_STROKE, sw=2.6)
        self.line(cx - 2, cy + 7, cx - 2, cy + 15, stroke=C_BODY_STROKE, sw=2.6)
        self.line(cx - 2, cy - 10, cx + 14, cy - 10, stroke=C_BODY_STROKE, sw=2.4)
        self.line(cx + 14, cy - 10, cx + 14, cy - 32, stroke=C_BODY_STROKE, sw=2.4)
        self.line(cx - 2, cy + 10, cx + 14, cy + 10, stroke=C_BODY_STROKE, sw=2.4)
        self.line(cx - 2, cy, cx + 14, cy, stroke=C_BODY_STROKE, sw=2)
        self.line(cx + 14, cy, cx + 14, cy + 32, stroke=C_BODY_STROKE, sw=2.4)
        self.raw(f'<polygon points="{cx-1},{cy} {cx+7},{cy-4} {cx+7},{cy+4}" fill="{C_BODY_STROKE}"/>')
        self.text(cx + 18, cy - 16, "D", size=10.5, fill=C_MUTED, weight="700", mono=True)
        self.text(cx - 14, cy + 4, "G", size=10.5, fill=C_MUTED, weight="700", anchor="end", mono=True)
        self.text(cx + 18, cy + 24, "S", size=10.5, fill=C_MUTED, weight="700", mono=True)
        self.text(cx + 34, cy - 4, ref, size=13, fill=C_REF, weight="800", mono=True)
        self.text(cx + 34, cy + 13, part, size=12.5, fill=C_VAL, weight="800", mono=True)
        return ((cx - 34, cy + 10), (cx + 14, cy - 32), (cx + 14, cy + 32))

    def led_v(self, cx: float, cy: float, color: str, ref: str, label: str) -> None:
        self.line(cx, cy - 24, cx, cy - 9, stroke=C_BODY_STROKE, sw=2.2)
        self.raw(f'<polygon points="{cx-11},{cy-9} {cx+11},{cy-9} {cx},{cy+9}" fill="{color}" stroke="{C_BODY_STROKE}" stroke-width="1.8"/>')
        self.line(cx - 11, cy + 9, cx + 11, cy + 9, stroke=C_BODY_STROKE, sw=2.6)
        self.line(cx, cy + 9, cx, cy + 24, stroke=C_BODY_STROKE, sw=2.2)
        self.line(cx + 12, cy - 2, cx + 21, cy - 10, stroke=color, sw=1.8)
        self.line(cx + 13, cy + 5, cx + 22, cy - 3, stroke=color, sw=1.8)
        self.text(cx - 15, cy - 3, ref, size=11.5, fill=C_REF, weight="800", anchor="end", mono=True)
        self.text(cx - 15, cy + 12, label, size=11, fill=C_VAL, weight="700", anchor="end", mono=True)

    def build_svg(self) -> str:
        self.raw(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">')
        self.raw("""
<defs>
  <pattern id="edaGrid" width="40" height="40" patternUnits="userSpaceOnUse">
    <path d="M 40 0 L 0 0 0 40" fill="none" stroke="#EEF2F7" stroke-width="1"/>
  </pattern>
</defs>
""")
        self.rect(0, 0, W, H, fill=C_PAPER)
        self.rect(48, 48, W - 96, H - 96, fill="url(#edaGrid)")

        # Classic Altium Double Sheet Frame + Zone Coordinates (1..8, A..F)
        self.rect(24, 24, W - 48, H - 48, fill="none", stroke=C_BORDER, sw=2.2)
        self.rect(48, 48, W - 96, H - 96, fill="none", stroke=C_BORDER, sw=1.4)
        cols_n = 8
        col_w = (W - 96) / cols_n
        for i in range(cols_n):
            cx = 48 + (i + 0.5) * col_w
            if i > 0:
                x_t = 48 + i * col_w
                self.line(x_t, 24, x_t, 48, stroke=C_BORDER, sw=1.2)
                self.line(x_t, H - 48, x_t, H - 24, stroke=C_BORDER, sw=1.2)
            self.text(cx, 41, str(i + 1), size=13, fill=C_MUTED, weight="700", anchor="middle", mono=True)
            self.text(cx, H - 31, str(i + 1), size=13, fill=C_MUTED, weight="700", anchor="middle", mono=True)
        rows_l = ["A", "B", "C", "D", "E", "F"]
        row_h = (H - 96) / len(rows_l)
        for i, rl in enumerate(rows_l):
            cy = 48 + (i + 0.5) * row_h
            if i > 0:
                y_t = 48 + i * row_h
                self.line(24, y_t, 48, y_t, stroke=C_BORDER, sw=1.2)
                self.line(W - 48, y_t, W - 24, y_t, stroke=C_BORDER, sw=1.2)
            self.text(36, cy + 5, rl, size=13, fill=C_MUTED, weight="700", anchor="middle", mono=True)
            self.text(W - 36, cy + 5, rl, size=13, fill=C_MUTED, weight="700", anchor="middle", mono=True)

        # =====================================================================
        # CENTER: U1 — ESP32-S3-WROOM-1/1U-N16R8 (x=1080..1500, y=150..1070)
        # =====================================================================
        u1_x, u1_y, u1_w, u1_h = 1080, 150, 420, 920
        self.open_g("grp-mcu", "mcu")
        self.section_title(u1_x, u1_y - 26, "2. MCU (BARE MODULE)")
        self.open_g(data_group="mcu", data_item="c_esp32", cls="checkable")
        self.rect(u1_x, u1_y, u1_w, u1_h, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.6, rx=3)
        self.text(u1_x + 12, u1_y - 6, "U1", size=16, fill=C_REF, weight="800", mono=True)
        self.text(u1_x + u1_w - 12, u1_y - 6, "ESP32-S3-WROOM-1/1U-N16R8", size=14.5, fill=C_VAL, weight="800", anchor="end", mono=True)

        # Subtle center emblem inside U1
        self.rect(u1_x + 120, u1_y + 26, 180, 42, fill="#F8FAFC", stroke="#CBD5E1", sw=1, rx=4)
        self.text(u1_x + u1_w / 2, u1_y + 44, "16 MB Flash / 8 MB PSRAM", size=11.5, fill=C_MUTED, weight="700", anchor="middle", mono=True)
        self.text(u1_x + u1_w / 2, u1_y + 60, "3.3 V logic · Antenna top", size=10.5, fill=C_SUB, anchor="middle")

        # NC / Strapping block inside bottom of U1
        self.rect(u1_x + 22, u1_y + u1_h - 108, u1_w - 44, 88, fill="#FEF2F2", stroke="#FCA5A5", sw=1.2, rx=4)
        self.text(u1_x + u1_w / 2, u1_y + u1_h - 86, "DO NOT CONNECT / RESTRICTED PINS:", size=11.5, fill=C_PWR, weight="800", anchor="middle")
        self.text(u1_x + u1_w / 2, u1_y + u1_h - 65, "P28-30 (GPIO35-37): Octal PSRAM — DO NOT SOLDER!", size=11, fill=C_PWR, weight="700", anchor="middle", mono=True)
        self.text(u1_x + u1_w / 2, u1_y + u1_h - 46, "P15(IO3), P16(IO46), P26(IO45), P27(IO0): Boot free", size=10.5, fill=C_MUTED, anchor="middle", mono=True)
        self.text(u1_x + u1_w / 2, u1_y + u1_h - 28, "Auto-reset via Native USB (no buttons needed)", size=10.5, fill=C_SUB, anchor="middle")
        self.close_g()

        # Left pins of U1 (col can be WIRE_STYLES key or hex color)
        u1_left_pins = [
            (210, "2", "3V3", "+3,3 V", C_PWR, "power", "w_helm_3v3"),
            (310, "3", "EN", "EN", C_VAL, "power", "c_en_rc"),
            (410, "1,40,41", "GND (incl. EPAD)", "GND", C_GND, "power", "w_helm_gnd"),
            (515, "4", "GPIO4", "EYE_R", "red", "eyes", "w_eye_r"),
            (565, "5", "GPIO5", "EYE_G", "green", "eyes", "w_eye_g"),
            (615, "6", "GPIO6", "EYE_B", "blue", "eyes", "w_eye_b"),
            (665, "7", "GPIO7", "EYE_W", "white", "eyes", "w_eye_w"),
            (810, "13", "GPIO19", "USB_D−", "white", "usb", "w_usb_dm"),
            (880, "14", "GPIO20", "USB_D+", "green", "usb", "w_usb_dp"),
        ]
        for py, pno, pname, net, col, grp, wid in u1_left_pins:
            self.open_g(data_group=grp, data_item=wid, cls="checkable")
            if col in WIRE_STYLES:
                st = WIRE_STYLES[col]
                self.wire_line(u1_x - 50, py, u1_x, py, col, sw=2.4, hit=True)
            else:
                st = None
                self.line(u1_x - 50, py, u1_x, py, stroke=col, sw=2.4, hit=True)
            self.text(u1_x - 10, py - 6, f"P{pno}", size=11.5, fill=C_REF, weight="700", anchor="end", mono=True)
            self.text(u1_x + 12, py + 4.5, pname, size=12.5, fill=C_VAL, weight="800", mono=True)
            # Net ports for EYE_R/G/B/W
            if net.startswith("EYE_") and st is not None:
                self.wire_line(u1_x - 50, py, u1_x - 120, py, col, sw=2.4, hit=True)
                self.net_port(u1_x - 120, py, net, direction="left", color=st["port_stroke"], bg=st["port_bg"], text_color=st["port_txt"])
            self.close_g()

        # Right pins of U1
        u1_right_pins = [
            (210, "10", "GPIO17", "UART_TX", "green", "power", "w_helm_tx"),
            (265, "11", "GPIO18", "UART_RX", "white", "power", "w_helm_rx"),
            (400, "12", "GPIO8", "I2C_SDA", "blue", "imu", "w_imu_sda"),
            (460, "17", "GPIO9", "I2C_SCL", "yellow", "imu", "w_imu_scl"),
            (660, "19", "GPIO11", "SPI_MOSI", "green", "display", "w_disp_sda"),
            (720, "20", "GPIO12", "SPI_SCLK", "white", "display", "w_disp_scl"),
            (780, "21", "GPIO13", "DISP_DC", "lightblue", "display", "w_disp_dc"),
            (840, "22", "GPIO14", "DISP_RST", "yellow", "display", "w_disp_res"),
            (900, "23", "GPIO21", "DISP_BLK", "white", "display", "w_disp_blk"),
        ]
        for py, pno, pname, net, col, grp, wid in u1_right_pins:
            self.open_g(data_group=grp, data_item=wid, cls="checkable")
            st = WIRE_STYLES[col]
            self.wire_line(u1_x + u1_w, py, u1_x + u1_w + 50, py, col, sw=2.4, hit=True)
            self.text(u1_x + u1_w + 10, py - 6, f"P{pno}", size=11.5, fill=C_REF, weight="700", anchor="start", mono=True)
            self.text(u1_x + u1_w - 12, py + 4.5, pname, size=12.5, fill=C_VAL, weight="800", anchor="end", mono=True)
            if net.startswith("UART_"):
                self.wire_line(u1_x + u1_w + 50, py, u1_x + u1_w + 120, py, col, sw=2.4, hit=True)
                self.net_port(u1_x + u1_w + 120, py, net, direction="right", color=st["port_stroke"], bg=st["port_bg"], text_color=st["port_txt"])
            self.close_g()
        self.close_g()

        # =====================================================================
        # TOP-LEFT: 1. POWER, DECOUPLING & EN RESET (J1 + C1, C2, R1, C3)
        # =====================================================================
        self.open_g("grp-power", "power")
        self.section_title(96, 124, "1. HINGE (J1), DECOUPLING & RESET RC (DIRECTLY AT PADS 1–3)")

        # J1 (J_HELM) symbol at x=120..300, y=170..480
        j1x, j1y, j1w, j1h = 120, 170, 190, 320
        self.open_g(data_group="power", data_item="c_helm_conn", cls="checkable")
        self.rect(j1x, j1y, j1w, j1h, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.4, rx=3)
        self.text(j1x + 8, j1y - 8, "J1", size=15, fill=C_REF, weight="800", mono=True)
        self.text(j1x + j1w, j1y - 8, "J_HELM (4-Pin)", size=13, fill=C_VAL, weight="800", anchor="end", mono=True)
        self.text(j1x + j1w / 2, j1y + j1h + 22, "In helmet: 3.3 V Buck Regulator (>= 800 mA)", size=11.5, fill=C_PWR, weight="700", anchor="middle")
        self.text(j1x + j1w / 2, j1y + j1h + 40, "+ Main controller (no regulator in mask!)", size=11, fill=C_MUTED, anchor="middle")
        self.close_g()

        # J1 Pin 1 (+3.3V, y=210) -> horizontal red bus straight to U1 P2 (y=210)
        self.open_g(data_group="power", data_item="w_helm_3v3", cls="checkable")
        self.text(j1x + j1w - 12, 214, "1  +3.3 V", size=12.5, fill=C_PWR, weight="800", anchor="end", mono=True)
        self.line(j1x + j1w, 210, u1_x - 50, 210, stroke=C_PWR, sw=2.8, hit=True)
        self.pwr_bar(334, 210, "+3.3V")
        self.net_label(372, 206, "+3.3V (Red, AWG22-24)", C_PWR)
        self.close_g()

        # J1 Pin 2 (GND, y=410) -> straight black bus to U1 P1,40,41 (y=410)
        self.open_g(data_group="power", data_item="w_helm_gnd", cls="checkable")
        self.text(j1x + j1w - 12, 414, "2  GND", size=12.5, fill=C_GND, weight="800", anchor="end", mono=True)
        self.line(j1x + j1w, 410, u1_x - 50, 410, stroke=C_GND, sw=2.6, hit=True)
        self.net_label(345, 406, "GND (Blk, AWG22-24)", C_GND)
        self.gnd_bar(334, 410, "")
        self.close_g()

        # J1 Pin 3 & 4 (UART_TX / UART_RX) -> Altium Net Ports right beside J1
        self.open_g(data_group="power", data_item="w_helm_tx", cls="checkable")
        st_tx = WIRE_STYLES["green"]
        self.text(j1x + j1w - 12, 276, "3  UART_TX (Green)", size=12, fill=st_tx["text"], weight="700", anchor="end", mono=True)
        self.wire_line(j1x + j1w, 272, j1x + j1w + 48, 272, "green", sw=2.4, hit=True)
        self.net_port(j1x + j1w + 48, 272, "UART_TX", direction="right", color=st_tx["port_stroke"], bg=st_tx["port_bg"], text_color=st_tx["port_txt"])
        self.close_g()

        self.open_g(data_group="power", data_item="w_helm_rx", cls="checkable")
        st_rx = WIRE_STYLES["white"]
        self.text(j1x + j1w - 12, 344, "4  UART_RX (White)", size=12, fill=st_rx["text"], weight="700", anchor="end", mono=True)
        self.wire_line(j1x + j1w, 340, j1x + j1w + 48, 340, "white", sw=2.4, hit=True)
        self.net_port(j1x + j1w + 48, 340, "UART_RX", direction="right", color=st_rx["port_stroke"], bg=st_rx["port_bg"], text_color=st_rx["port_txt"])
        self.close_g()

        # EN rail (y=310) starts cleanly at x=730 -> U1 P3 (EN)
        self.open_g(data_group="power", data_item="c_en_rc", cls="checkable")
        self.line(740, 310, u1_x - 50, 310, stroke=C_WIRE, sw=2.4, hit=True)
        self.net_label(920, 306, "EN (P3)", C_WIRE)
        self.close_g()

        # C1 (10 uF) & C2 (100 nF) bridging Pad 2 (y=210) <-> Pad 1 (y=410)
        self.open_g(data_group="power", data_item="c_decouple", cls="checkable")
        for cx_c, ref_c, val_c, pol, sub_c in [(530, "C1", "10 µF", True, ">=6,3V P2↔P1"), (645, "C2", "100 nF", False, "P2↔P1")]:
            self.circle(cx_c, 210, 4.2, fill=C_PWR)
            self.circle(cx_c, 410, 4.2, fill=C_GND)
            self.line(cx_c, 210, cx_c, 280, stroke=C_BODY_STROKE, sw=2.2, hit=True)
            self.cap_v(cx_c, 310, ref_c, val_c, polarized=pol, sub=sub_c, label_right=True)
            self.line(cx_c, 340, cx_c, 410, stroke=C_BODY_STROKE, sw=2.2, hit=True)
        self.close_g()

        # R1 (10 kOhm) bridging Pad 2 (y=210) <-> Pad 3 EN (y=310)
        # C3 (1 uF) bridging Pad 3 EN (y=310) <-> Pad 1 GND (y=410)
        self.open_g(data_group="power", data_item="c_en_rc", cls="checkable")
        x_en_rc = 785
        self.circle(x_en_rc, 210, 4.2, fill=C_PWR)
        self.circle(x_en_rc, 310, 4.2, fill=C_WIRE)
        self.circle(x_en_rc, 410, 4.2, fill=C_GND)
        self.resistor_v(x_en_rc, 260, "R1", "10 kΩ", sub="P2↔P3", label_right=True)
        self.line(x_en_rc, 210, x_en_rc, 224, stroke=C_BODY_STROKE, sw=2.2, hit=True)
        self.line(x_en_rc, 296, x_en_rc, 310, stroke=C_BODY_STROKE, sw=2.2, hit=True)
        self.cap_v(x_en_rc, 360, "C3", "1 µF", polarized=False, sub="P3↔P1", label_right=True)
        self.line(x_en_rc, 310, x_en_rc, 330, stroke=C_BODY_STROKE, sw=2.2, hit=True)
        self.line(x_en_rc, 390, x_en_rc, 410, stroke=C_BODY_STROKE, sw=2.2, hit=True)
        self.close_g()
        self.close_g()

        # =====================================================================
        # BOTTOM-LEFT: 3. NATIVE USB SERVICE (J2 + R2, R3)
        # =====================================================================
        self.open_g("grp-usb", "usb")
        self.section_title(96, 710, "3. NATIVE USB SERVICE PORT (J2 · AUTO-RESET UPLOAD)")

        j2x, j2y, j2w, j2h = 120, 745, 200, 290
        self.open_g(data_group="usb", data_item="c_usb_parts", cls="checkable")
        self.rect(j2x, j2y, j2w, j2h, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.4, rx=3)
        self.text(j2x + 8, j2y - 8, "J2", size=15, fill=C_REF, weight="800", mono=True)
        self.text(j2x + j2w, j2y - 8, "J_USB (4-Pin)", size=13, fill=C_VAL, weight="800", anchor="end", mono=True)
        self.close_g()

        # Pin 1 VBUS -> NC
        self.open_g(data_group="usb", data_item="w_usb_gnd", cls="checkable")
        self.text(j2x + j2w - 12, 774, "1  VBUS +5V", size=12, fill=C_PWR, weight="700", anchor="end", mono=True)
        self.line(j2x + j2w, 770, j2x + j2w + 54, 770, stroke=C_PWR, sw=2.2, dash="5,4")
        self.nc_mark(j2x + j2w + 62, 770, "NC — INSULATE! (NEVER +5V TO U1)")
        self.close_g()

        # Pin 2 D- (y=810) -> R2 (22 Ohm) -> U1 P13 (y=810)
        self.open_g(data_group="usb", data_item="w_usb_dm", cls="checkable")
        st_dm = WIRE_STYLES["white"]
        self.text(j2x + j2w - 12, 814, "2  USB D− (White)", size=12, fill=st_dm["text"], weight="800", anchor="end", mono=True)
        self.wire_line(j2x + j2w, 810, 620, 810, "white", sw=2.4, hit=True)
        self.resistor_h(658, 810, "R2", "22 Ω", label_above=True)
        self.wire_line(696, 810, u1_x - 50, 810, "white", sw=2.4, hit=True)
        self.net_label(800, 806, "USB_D− (White · near P13)", st_dm["text"])
        self.close_g()

        # Pin 3 D+ (y=880) -> R3 (22 Ohm) -> U1 P14 (y=880)
        self.open_g(data_group="usb", data_item="w_usb_dp", cls="checkable")
        st_dp = WIRE_STYLES["green"]
        self.text(j2x + j2w - 12, 884, "3  USB D+ (Green)", size=12, fill=st_dp["text"], weight="800", anchor="end", mono=True)
        self.wire_line(j2x + j2w, 880, 620, 880, "green", sw=2.4, hit=True)
        self.resistor_h(658, 880, "R3", "22 Ω", label_above=False)
        self.wire_line(696, 880, u1_x - 50, 880, "green", sw=2.4, hit=True)
        self.net_label(800, 876, "USB_D+ (Green · near P14)", st_dp["text"])
        self.close_g()

        # Pin 4 GND (y=965) -> GND symbol
        self.open_g(data_group="usb", data_item="w_usb_gnd", cls="checkable")
        self.text(j2x + j2w - 12, 969, "4  GND", size=12.5, fill=C_GND, weight="800", anchor="end", mono=True)
        self.line(j2x + j2w, 965, 380, 965, stroke=C_GND, sw=2.6, hit=True)
        self.gnd_bar(380, 965, "GND")
        self.close_g()
        self.close_g()

        # =====================================================================
        # TOP-RIGHT: 4. IMU MPU-92.65 (I2C, NO EXT. PULL-UPS)
        # =====================================================================
        self.open_g("grp-imu", "imu")
        u3x, u3y, u3w, u3h = 2040, 170, 320, 380
        self.section_title(u3x - 80, 124, "4. IMU SENSOR (I²C · NO EXT. PULL-UPS)")

        self.open_g(data_group="imu", data_item="c_imu", cls="checkable")
        self.rect(u3x, u3y, u3w, u3h, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.4, rx=3)
        self.text(u3x + 8, u3y - 8, "U3", size=15, fill=C_REF, weight="800", mono=True)
        self.text(u3x + u3w, u3y - 8, "MPU-92.65 (blue, 0x68)", size=13, fill=C_VAL, weight="800", anchor="end", mono=True)
        self.text(u3x + u3w / 2, u3y + 28, "On-board pull-ups populated", size=11, fill="#047857", weight="700", anchor="middle")
        self.text(u3x + u3w / 2, u3y + 46, "Test: pio run -e imu_test_esp32s3", size=10.5, fill=C_MUTED, anchor="middle", mono=True)
        self.close_g()

        # Straight I2C wires from U1 (x=1550) to U3 (x=2040)
        self.open_g(data_group="imu", data_item="w_imu_sda", cls="checkable")
        self.text(u3x + 12, 404, "SDA", size=12.5, fill=C_VAL, weight="800", mono=True)
        self.wire_line(u1_x + u1_w + 50, 400, u3x, 400, "blue", sw=2.4, hit=True)
        self.net_label(1785, 396, "I2C_SDA (P12 -> U3) · Blue", WIRE_STYLES["blue"]["text"])
        self.close_g()

        self.open_g(data_group="imu", data_item="w_imu_scl", cls="checkable")
        self.text(u3x + 12, 464, "SCL", size=12.5, fill=C_VAL, weight="800", mono=True)
        self.wire_line(u1_x + u1_w + 50, 460, u3x, 460, "yellow", sw=2.4, hit=True)
        self.net_label(1785, 456, "I2C_SCL (P17 -> U3) · Yellow", WIRE_STYLES["yellow"]["text"])
        self.close_g()

        # U3 Power, NCS, AD0, NC pins on right side of U3
        self.open_g(data_group="imu", data_item="w_imu_pwr", cls="checkable")
        self.text(u3x + u3w - 12, 224, "VCC", size=12, fill=C_PWR, weight="800", anchor="end", mono=True)
        self.line(u3x + u3w, 220, u3x + u3w + 70, 220, stroke=C_PWR, sw=2.6, hit=True)
        self.pwr_bar(u3x + u3w + 70, 220, "+3.3V")

        self.text(u3x + u3w - 12, 334, "GND", size=12, fill=C_GND, weight="800", anchor="end", mono=True)
        self.text(u3x + u3w - 12, 384, "AD0 (0x68)", size=11.5, fill=C_GND, weight="700", anchor="end", mono=True)
        self.line(u3x + u3w, 330, u3x + u3w + 130, 330, stroke=C_GND, sw=2.4, hit=True)
        self.line(u3x + u3w, 380, u3x + u3w + 130, 380, stroke=C_GND, sw=2.4, hit=True)
        self.line(u3x + u3w + 130, 330, u3x + u3w + 130, 405, stroke=C_GND, sw=2.4)
        self.gnd_bar(u3x + u3w + 130, 405, "GND")
        self.close_g()

        self.open_g(data_group="imu", data_item="w_imu_ncs", cls="checkable")
        self.text(u3x + u3w - 12, 274, "NCS (I²C!)", size=12, fill=C_PWR, weight="700", anchor="end", mono=True)
        self.line(u3x + u3w, 270, u3x + u3w + 150, 270, stroke=C_PWR, sw=2.2, hit=True)
        self.pwr_bar(u3x + u3w + 150, 270, "+3.3V (NEVER GND!)")
        self.close_g()

        for ny, nname in [(450, "EDA"), (480, "ECL"), (510, "INT"), (538, "FSYNC")]:
            self.text(u3x + u3w - 12, ny + 4, nname, size=11, fill=C_SUB, anchor="end", mono=True)
            self.line(u3x + u3w, ny, u3x + u3w + 34, ny, stroke=C_SUB, sw=1.8, dash="4,3")
            self.nc_mark(u3x + u3w + 42, ny, "NC")
        self.close_g()

        # =====================================================================
        # MID-RIGHT: 5. HUD DISPLAY ST7789 (SPI, NO RESISTORS)
        # =====================================================================
        self.open_g("grp-display", "display")
        u2x, u2y, u2w, u2h = 2040, 636, 320, 430
        self.section_title(u2x - 80, 594, "5. HUD DISPLAY (SPI · NO RESISTORS)")

        self.open_g(data_group="display", data_item="c_display", cls="checkable")
        self.rect(u2x, u2y, u2w, u2h, fill=C_BODY_FILL, stroke=C_BODY_STROKE, sw=2.4, rx=3)
        self.text(u2x + 8, u2y - 8, "U2", size=15, fill=C_REF, weight="800", mono=True)
        self.text(u2x + u2w, u2y - 8, "ST7789 240×135 IPS", size=13, fill=C_VAL, weight="800", anchor="end", mono=True)
        self.text(u2x + u2w / 2, u2y + 394, "Label the 3 white wires (SCL, CS, BLK)!", size=11, fill=C_PWR, weight="700", anchor="middle")
        self.text(u2x + u2w / 2, u2y + 414, "MADCTL 0x68 (mirrored + BGR) · no MISO", size=10.5, fill=C_MUTED, anchor="middle")
        self.close_g()

        # Straight SPI & Backlight wires from U1 P19..P23 (y=660, 720, 780, 840, 900) to U2
        spi_lines = [
            (660, "SDA (MOSI)", "Green", "#16A34A", "green", "SPI_MOSI (P19)", "w_disp_sda"),
            (720, "SCL (SCLK)", "White ⚠️", "#F8FAFC", "white", "SPI_SCLK (P20)", "w_disp_scl"),
            (780, "DC", "Light Blue", "#38BDF8", "lightblue", "DISP_DC (P21)", "w_disp_dc"),
            (840, "RES (RST)", "Yellow", "#FACC15", "yellow", "DISP_RST (P22)", "w_disp_res"),
            (900, "BLK (BL)", "White ⚠️", "#F8FAFC", "white", "DISP_BLK (P23)", "w_disp_blk"),
        ]
        for py, upin, col_txt, dot_col, wkind, net_txt, wid in spi_lines:
            st = WIRE_STYLES[wkind]
            self.open_g(data_group="display", data_item=wid, cls="checkable")
            self.text(u2x + 12, py + 4.5, upin, size=12.5, fill=C_VAL, weight="800", mono=True)
            self.wire_line(u1_x + u1_w + 50, py, u2x, py, wkind, sw=2.4, hit=True)
            self.circle(1750, py, 6, fill=dot_col, stroke=st["stroke"], sw=1.6)
            self.net_label(1766, py, f"{net_txt} · {col_txt}", st["text"])
            self.close_g()

        # U2 Power & CS on right side
        self.open_g(data_group="display", data_item="w_disp_pwr", cls="checkable")
        self.text(u2x + u2w - 12, 664, "VCC (Red)", size=12, fill=C_PWR, weight="800", anchor="end", mono=True)
        self.line(u2x + u2w, 660, u2x + u2w + 70, 660, stroke=C_PWR, sw=2.6, hit=True)
        self.pwr_bar(u2x + u2w + 70, 660, "+3.3V")

        self.text(u2x + u2w - 12, 744, "GND (Blk)", size=12, fill=C_GND, weight="800", anchor="end", mono=True)
        self.line(u2x + u2w, 740, u2x + u2w + 70, 740, stroke=C_GND, sw=2.4, hit=True)
        self.close_g()

        self.open_g(data_group="display", data_item="w_disp_cs", cls="checkable")
        self.text(u2x + u2w - 12, 794, "CS (White)", size=12, fill=WIRE_STYLES["white"]["text"], weight="800", anchor="end", mono=True)
        self.wire_line(u2x + u2w, 790, u2x + u2w + 70, 790, "white", sw=2.4, hit=True)
        self.line(u2x + u2w + 70, 740, u2x + u2w + 70, 815, stroke=C_GND, sw=2.4)
        self.gnd_bar(u2x + u2w + 70, 815, "GND (TFT_CS=-1)")
        self.close_g()
        self.close_g()

        # =====================================================================
        # BOTTOM FULL STRIP: 6. EYE DRIVER STAGES (4x AO3400, R4..R19)
        # =====================================================================
        self.open_g("grp-eyes", "eyes")
        self.section_title(96, 1185, "6. EYE DRIVER STAGES — 4× AO3400 (1 MOSFET PER COLOR CHANNEL, SEPARATE SERIES RESISTORS L & R)")

        eye_channels = [
            ("RED (R)", "EYE_R", "Q1", "R4", "R8", "R12", "R13", "68 Ω", "D1L", "D1R", "#DC2626", "red", "w_eye_r"),
            ("GREEN (G)", "EYE_G", "Q2", "R5", "R9", "R14", "R15", "10–15 Ω*", "D1L", "D1R", "#16A34A", "green", "w_eye_g"),
            ("BLUE (B)", "EYE_B", "Q3", "R6", "R10", "R16", "R17", "10–15 Ω*", "D1L", "D1R", "#2563EB", "blue", "w_eye_b"),
            ("WHITE (W)", "EYE_W", "Q4", "R7", "R11", "R18", "R19", "per LED", "D2L", "D2R", "#475569", "white", "w_eye_w"),
        ]
        for idx, (ch_lbl, port_nm, qref, rg_ref, rp_ref, rl_ref, rr_ref, rser_val, dl_ref, dr_ref, led_col, wkind, wid) in enumerate(eye_channels):
            st_eye = WIRE_STYLES[wkind]
            cx0 = 110 + idx * 505
            self.rect(cx0 - 14, 1215, 480, 680, fill="#FAFCFF", stroke="#E2E8F0", sw=1.4, rx=6)
            self.text(cx0 + 2, 1244, f"CHANNEL {ch_lbl}", size=14.5, fill=led_col, weight="800")

            # Two parallel LED + R_ser branches hanging from +3.3V rail (y=1295)
            xl, xr = cx0 + 215, cx0 + 365
            x_drain = (xl + xr) / 2  # cx0 + 290

            self.open_g(data_group="eyes", data_item="w_eye_anode", cls="checkable")
            self.line(xl, 1295, xr, 1295, stroke=C_PWR, sw=2.8, hit=True)
            self.pwr_bar(x_drain, 1295, "+3.3V (CA)")
            self.circle(xl, 1295, 3.8, fill=C_PWR)
            self.circle(xr, 1295, 3.8, fill=C_PWR)
            self.close_g()

            # LEDs (y=1340) & R_ser L/R (y=1450)
            self.open_g(data_group="eyes", data_item="c_leds", cls="checkable")
            for lx_p, d_ref, side_txt in [(xl, dl_ref, "Left"), (xr, dr_ref, "Right")]:
                self.line(lx_p, 1295, lx_p, 1320, stroke=C_PWR, sw=2.2)
                self.led_v(lx_p, 1344, led_col, d_ref, side_txt)
            self.close_g()

            self.open_g(data_group="eyes", data_item="c_led_res", cls="checkable")
            for lx_p, r_ref in [(xl, rl_ref), (xr, rr_ref)]:
                self.line(lx_p, 1368, lx_p, 1414, stroke=C_BODY_STROKE, sw=2.2)
                self.resistor_v(lx_p, 1450, r_ref, rser_val, label_right=True)
                self.wire_line(lx_p, 1486, lx_p, 1525, wkind, sw=2.4, hit=True)
            self.wire_line(xl, 1525, xr, 1525, wkind, sw=2.6, hit=True)
            self.circle(x_drain, 1525, 4.2, fill=st_eye["inner"] or st_eye["stroke"], stroke=st_eye["stroke"], sw=1.4)
            self.wire_line(x_drain, 1525, x_drain, 1578, wkind, sw=2.6, hit=True)
            self.close_g()

            # Single shared MOSFET Qx centered with Drain at x_drain -> cx = x_drain - 14
            m_cx, m_cy = x_drain - 14, 1610
            self.open_g(data_group="eyes", data_item="c_mosfets", cls="checkable")
            g_pt, d_pt, s_pt = self.nmos_eda(m_cx, m_cy, qref, "AO3400")
            self.line(s_pt[0], s_pt[1], s_pt[0], 1730, stroke=C_GND, sw=2.4)
            self.gnd_bar(s_pt[0], 1730, "GND")
            self.close_g()

            # Gate resistor (100 Ohm) + Pulldown (10 kOhm) + Port
            gx, gy = g_pt
            self.open_g(data_group="eyes", data_item=wid, cls="checkable")
            self.net_port(cx0 + 72, gy, port_nm, direction="left", color=st_eye["port_stroke"], bg=st_eye["port_bg"], text_color=st_eye["port_txt"])
            self.wire_line(cx0 + 72, gy, cx0 + 110, gy, wkind, sw=2.4, hit=True)
            self.close_g()

            self.open_g(data_group="eyes", data_item="c_gate_res", cls="checkable")
            self.resistor_h(cx0 + 148, gy, rg_ref, "100 Ω", label_above=True)
            self.wire_line(cx0 + 186, gy, gx, gy, wkind, sw=2.4, hit=True)
            pd_x = cx0 + 210
            self.circle(pd_x, gy, 4, fill=st_eye["inner"] or st_eye["stroke"], stroke=st_eye["stroke"], sw=1.4)
            self.line(pd_x, gy, pd_x, gy + 22, stroke=C_BODY_STROKE, sw=2.2)
            self.resistor_v(pd_x, gy + 58, rp_ref, "10 kΩ", label_right=False)
            self.line(pd_x, gy + 94, pd_x, 1730, stroke=C_GND, sw=2.2)
            self.gnd_bar(pd_x, 1730, "GND")
            self.close_g()

            # Channel footer note
            self.text(cx0 + 2, 1840, "* G/B: starting values, measure current per branch.", size=11, fill=C_MUTED)
            self.text(cx0 + 2, 1858, "  W: size series resistor for your white LEDs.", size=11, fill=C_MUTED)
        self.close_g()

        # =====================================================================
        # BOTTOM-RIGHT: PINOUT INSET & CLASSIC ALTIUM TITLE BLOCK
        # =====================================================================
        tx, ty, tw = 2130, 1215, 600
        # Compact Pinout Reference Box
        self.rect(tx, ty, tw, 315, fill="#FAFCFF", stroke=C_BORDER, sw=1.5, rx=4)
        self.text(tx + 18, ty + 28, "COMPONENT PINOUTS (TOP VIEW)", size=13.5, fill=C_BORDER, weight="800")
        self.line(tx + 16, ty + 38, tx + tw - 16, ty + 38, stroke="#CBD5E1", sw=1.2)

        # SOT-23 AO3400
        sx_c, sy_c = tx + 135, ty + 145
        self.text(sx_c, ty + 66, "AO3400 (SOT-23)", size=12.5, fill=C_REF, weight="800", anchor="middle", mono=True)
        self.rect(sx_c - 34, sy_c - 20, 68, 40, fill="#1E293B", stroke="#0F172A", sw=1.5, rx=3)
        self.text(sx_c, sy_c + 4, "AO3400", size=11, fill="#F8FAFC", weight="700", anchor="middle", mono=True)
        self.rect(sx_c - 8, sy_c - 34, 16, 14, fill="#CBD5E1", stroke=C_BORDER, sw=1)
        self.text(sx_c, sy_c - 40, "3: Drain (R_ser L+R)", size=11, fill=C_WIRE, weight="800", anchor="middle", mono=True)
        self.rect(sx_c - 28, sy_c + 20, 16, 14, fill="#CBD5E1", stroke=C_BORDER, sw=1)
        self.rect(sx_c + 12, sy_c + 20, 16, 14, fill="#CBD5E1", stroke=C_BORDER, sw=1)
        self.text(tx + 24, sy_c + 52, "1: Gate (100Ω)", size=11, fill=C_WIRE, weight="800", mono=True)
        self.text(tx + 252, sy_c + 52, "2: Source->GND", size=11, fill=C_GND, weight="800", anchor="end", mono=True)
        self.text(sx_c, sy_c + 82, "R_DS(on) < 50 mΩ (~2 mV @ 40 mA)", size=10.5, fill=C_MUTED, anchor="middle", mono=True)

        # RGB LED 4-pin
        self.line(tx + 286, ty + 52, tx + 286, ty + 298, stroke="#CBD5E1", sw=1.2)
        self.text(tx + 306, ty + 68, "4-Pin RGB LED (2×5×5 mm)", size=12.5, fill=C_VAL, weight="800")
        self.text(tx + 306, ty + 102, "Pin 1: R− (Cathode -> 68 Ω)", size=11.5, fill="#DC2626", weight="700", mono=True)
        self.text(tx + 306, ty + 130, "Pin 2: +CA (+3.3 V · longest leg)", size=11.5, fill=C_PWR, weight="800", mono=True)
        self.text(tx + 306, ty + 158, "Pin 3: G− (Cathode -> 10–15 Ω*)", size=11.5, fill="#16A34A", weight="700", mono=True)
        self.text(tx + 306, ty + 186, "Pin 4: B− (Cathode -> 10–15 Ω*)", size=11.5, fill="#2563EB", weight="700", mono=True)
        self.text(tx + 306, ty + 224, "White LEDs (D2L/R): check Vf & current", size=11, fill=C_MUTED)
        self.text(tx + 306, ty + 252, "Total budget: ~300 mA cont. @ 3.3 V", size=11, fill=C_PWR, weight="700")
        self.text(tx + 306, ty + 276, "Sorted list: docs/mask-verbindungsliste.md", size=10.5, fill=C_WIRE, mono=True)

        # Classic Engineering Title Block (bottom-right corner)
        tb_y, tb_h = 1560, 355
        self.rect(tx, tb_y, tw, tb_h, fill="#FFFFFF", stroke=C_BORDER, sw=2.2)
        self.line(tx, tb_y + 72, tx + tw, tb_y + 72, stroke=C_BORDER, sw=1.6)
        self.line(tx, tb_y + 165, tx + tw, tb_y + 165, stroke=C_BORDER, sw=1.4)
        self.line(tx, tb_y + 245, tx + tw, tb_y + 245, stroke=C_BORDER, sw=1.4)
        self.line(tx + 300, tb_y + 165, tx + 300, tb_y + tb_h, stroke=C_BORDER, sw=1.4)

        self.text(tx + 18, tb_y + 30, "IRON MAN HELMET HUD — MASK (SCHEMATIC)", size=18, fill=C_VAL, weight="800")
        self.text(tx + 18, tb_y + 56, "ESP32-S3-WROOM-1/1U-N16R8 · ST7789 · MPU-92.65 · 4× AO3400", size=12.5, fill=C_WIRE, weight="700", mono=True)

        self.text(tx + 18, tb_y + 98, "ARCHITECTURE & POWER", size=11, fill=C_SUB, weight="700")
        self.text(tx + 18, tb_y + 122, "• 3.3 V buck regulator (>= 800 mA) sits in HELMET (no regulator in mask)", size=12, fill=C_VAL, weight="700")
        self.text(tx + 18, tb_y + 145, "• 4-wire hinge (J1): +3.3 V, GND, UART TX (P10), UART RX (P11)", size=12, fill=C_VAL)

        self.text(tx + 18, tb_y + 190, "COMPONENT COUNT", size=10.5, fill=C_SUB, weight="700")
        self.text(tx + 18, tb_y + 214, "U1-U3, J1-J2, Q1-Q4 (4× AO3400)", size=12, fill=C_VAL, weight="700", mono=True)
        self.text(tx + 18, tb_y + 234, "R1-R19 (19× R), C1-C3 (3× C)", size=12, fill=C_VAL, weight="700", mono=True)

        self.text(tx + 318, tb_y + 190, "SIMPLIFICATIONS", size=10.5, fill=C_SUB, weight="700")
        self.text(tx + 318, tb_y + 214, "• No ext. I²C pull-ups", size=11.5, fill="#047857", weight="700")
        self.text(tx + 318, tb_y + 234, "• No RST/BOOT buttons", size=11.5, fill="#047857", weight="700")

        self.text(tx + 18, tb_y + 272, "DOCUMENT", size=10.5, fill=C_SUB, weight="700")
        self.text(tx + 18, tb_y + 298, "esp32s3-mask-complete-wiring", size=12.5, fill=C_VAL, weight="700", mono=True)
        self.text(tx + 18, tb_y + 324, "Solder list: docs/mask-verbindungsliste.md", size=11, fill=C_WIRE, mono=True)

        self.text(tx + 318, tb_y + 272, "SHEET / LICENSE", size=10.5, fill=C_SUB, weight="700")
        self.text(tx + 318, tb_y + 298, "Sheet 1 / 1  (2800 × 1980)", size=12.5, fill=C_VAL, weight="700", mono=True)
        self.text(tx + 318, tb_y + 324, "MIT License · Iron Man Helmet HUD", size=11, fill=C_MUTED)

        self.raw("</svg>")
        return "\n".join(self.parts)


def build_interactive_html(eda_svg: str, phys_svg: str) -> str:
    wires = [
        {"id": "w_helm_3v3", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "J1 Pin 1 (+3.3 V Red) → U1 Pad 2 (3V3) & +3.3 V rail"},
        {"id": "w_helm_gnd", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "J1 Pin 2 (GND Blk) → U1 Pads 1, 40 & bottom EPAD 41"},
        {"id": "c_decouple", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "C1 (10 µF) & C2 (100 nF) directly: Pad 2 (3V3) ↔ Pad 1 (GND)"},
        {"id": "c_en_rc", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "R1 (10 kΩ) Pad 2 ↔ Pad 3 (EN) & C3 (1 µF) Pad 3 ↔ Pad 1"},
        {"id": "w_helm_tx", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "U1 Pad 10 (GPIO17) → J1 Pin 3 (UART_TX, Green) → Helmet RX"},
        {"id": "w_helm_rx", "group": "power", "cat": "1. Hinge, Ground & Pads 1–3", "label": "Helmet TX → J1 Pin 4 (UART_RX, White) → U1 Pad 11 (GPIO18)"},
        {"id": "w_usb_dm", "group": "usb", "cat": "2. Native USB (J2)", "label": "J2 Pin 2 (D−, White) → R2 (22 Ω) → U1 Pad 13 (GPIO19)"},
        {"id": "w_usb_dp", "group": "usb", "cat": "2. Native USB (J2)", "label": "J2 Pin 3 (D+, Green) → R3 (22 Ω) → U1 Pad 14 (GPIO20)"},
        {"id": "w_usb_gnd", "group": "usb", "cat": "2. Native USB (J2)", "label": "J2 Pin 4 (GND) → Ground · Pin 1 (VBUS) stays NC/insulated!"},
        {"id": "w_disp_pwr", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 VCC (Red) → +3.3 V & GND (Blk) → GND"},
        {"id": "w_disp_sda", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 SDA/MOSI (Green) → U1 Pad 19 (GPIO11)"},
        {"id": "w_disp_scl", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 SCL/SCLK (White ⚠️) → U1 Pad 20 (GPIO12)"},
        {"id": "w_disp_dc", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 DC (Light Blue) → U1 Pad 21 (GPIO13)"},
        {"id": "w_disp_res", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 RES (Yellow) → U1 Pad 22 (GPIO14)"},
        {"id": "w_disp_cs", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 CS (White) tied to GND (TFT_CS = -1)"},
        {"id": "w_disp_blk", "group": "display", "cat": "3. HUD Display U2 (ST7789)", "label": "U2 BLK (White ⚠️) → U1 Pad 23 (GPIO21) Backlight / PWM"},
        {"id": "w_imu_pwr", "group": "imu", "cat": "4. IMU U3 (MPU-92.65)", "label": "U3 VCC → +3.3 V, GND → GND, AD0 → GND (0x68)"},
        {"id": "w_imu_sda", "group": "imu", "cat": "4. IMU U3 (MPU-92.65)", "label": "U3 SDA (Blue) directly → U1 Pad 12 (GPIO8)"},
        {"id": "w_imu_scl", "group": "imu", "cat": "4. IMU U3 (MPU-92.65)", "label": "U3 SCL (Yellow) directly → U1 Pad 17 (GPIO9)"},
        {"id": "w_imu_ncs", "group": "imu", "cat": "4. IMU U3 (MPU-92.65)", "label": "U3 NCS to +3.3 V or open (NEVER GND!)"},
        {"id": "w_eye_r", "group": "eyes", "cat": "5. Eyes Q1–Q4 (4× AO3400)", "label": "RED: U1 P4 → R4(100Ω)/R8(10kΩ) → Q1 → R12/R13 (2× 68 Ω)"},
        {"id": "w_eye_g", "group": "eyes", "cat": "5. Eyes Q1–Q4 (4× AO3400)", "label": "GREEN: U1 P5 → R5(100Ω)/R9(10kΩ) → Q2 → R14/R15 (2× 10–15 Ω*)"},
        {"id": "w_eye_b", "group": "eyes", "cat": "5. Eyes Q1–Q4 (4× AO3400)", "label": "BLUE: U1 P6 → R6(100Ω)/R10(10kΩ) → Q3 → R16/R17 (2× 10–15 Ω*)"},
        {"id": "w_eye_w", "group": "eyes", "cat": "5. Eyes Q1–Q4 (4× AO3400)", "label": "WHITE: U1 P7 → R7(100Ω)/R11(10kΩ) → Q4 → R18/R19 (per LED)"},
        {"id": "w_eye_anode", "group": "eyes", "cat": "5. Eyes Q1–Q4 (4× AO3400)", "label": "All eye anodes (+CA & White+) directly to +3.3 V"},
    ]

    components = [
        {"id": "c_esp32", "group": "mcu", "qty": "U1", "label": "ESP32-S3-WROOM-1/1U-N16R8", "note": "incl. EPAD 41 to GND; P28–30 PSRAM free!"},
        {"id": "c_helm_conn", "group": "power", "qty": "J1", "label": "J_HELM 4-pin hinge", "note": "Regulator (>=800 mA) sits in helmet"},
        {"id": "c_decouple", "group": "power", "qty": "C1,C2", "label": "10 µF (>=6.3 V) + 100 nF", "note": "directly U1 Pad 2 (3V3) ↔ Pad 1 (GND)"},
        {"id": "c_en_rc", "group": "power", "qty": "R1,C3", "label": "R1 (10 kΩ) + C3 (1 µF)", "note": "R1: P2↔P3, C3: P3↔P1 (no buttons needed)"},
        {"id": "c_usb_parts", "group": "usb", "qty": "J2,R2,R3", "label": "J_USB 4-pin + 2× 22 Ω", "note": "R2/R3 close to P13/P14; VBUS Pin 1 = NC"},
        {"id": "c_display", "group": "display", "qty": "U2", "label": "ST7789 240×135 IPS", "note": "No resistors; label white wires"},
        {"id": "c_imu", "group": "imu", "qty": "U3", "label": "MPU-92.65 IMU breakout", "note": "No ext. pull-ups (on-board suffices)"},
        {"id": "c_mosfets", "group": "eyes", "qty": "Q1–Q4", "label": "4× AO3400 N-MOSFET (SOT-23)", "note": "Q1=R, Q2=G, Q3=B, Q4=W (1 each for both eyes)"},
        {"id": "c_gate_res", "group": "eyes", "qty": "R4–R11", "label": "4× 100 Ω (R4–7) + 4× 10 kΩ (R8–11)", "note": "Gate R & gate pull-down at Q1–Q4"},
        {"id": "c_led_res", "group": "eyes", "qty": "R12–R19", "label": "2× 68 Ω + 4× 10–15 Ω* + 2× per LED", "note": "Separate cathode series R for L & R"},
        {"id": "c_leds", "group": "eyes", "qty": "D1–D2", "label": "2× RGB LED (+CA) + 2× white LED", "note": "RGB Pin 1 = red cathode; white 2 pins each"},
    ]

    checks = [
        {"id": "k_short", "label": "Continuity check +3.3 V ↔ GND: no short (> a few kΩ, also check Pad 41)."},
        {"id": "k_psu", "label": "Measure helmet regulator without mask: exact 3.30 V (±0.05 V) at J1 output."},
        {"id": "k_vbus", "label": "J2 Pin 1 (VBUS +5 V) completely insulated / disconnected."},
        {"id": "k_disp_imu", "label": "3 white display wires labeled; U3 NCS not tied to GND."},
        {"id": "k_strap", "label": "R1 (P2↔P3) & C3 (P3↔P1) populated; P15, P16, P26, P27 & P28–30 (PSRAM) free."},
        {"id": "k_led", "label": "Eye current verified per branch (G/B approx. 15–20 mA, W per LED datasheet)."},
    ]

    group_boxes = {
        "eda": {
            "all": [0, 0, W, H],
            "power": [60, 90, 1520, 480],
            "usb": [60, 680, 1480, 420],
            "imu": [1050, 90, 1560, 500],
            "display": [1050, 560, 1560, 520],
            "eyes": [60, 1150, 2100, 770],
        },
        "phys": {
            "all": [0, 0, 2120, 1280],
            "power": [10, 86, 1440, 350],
            "usb": [10, 480, 1240, 780],
            "imu": [820, 410, 1290, 580],
            "display": [800, 500, 660, 760],
            "eyes": [10, 260, 1240, 720],
        },
    }

    phys_embedded = phys_svg.replace('id="grp-', 'id="phys-grp-') if phys_svg else ""

    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Iron Man Mask — Altium/EDA Soldering &amp; Wiring Plan</title>
<style>
  :root {{
    --bg: #0b1324;
    --panel: #111c33;
    --border: #1e293b;
    --text: #e2e8f0;
    --muted: #94a3b8;
    --cyan: #38bdf8;
    --gold: #f59e0b;
    --green: #10b981;
  }}
  * {{ box-sizing: border-box; }}
  html, body {{ margin: 0; padding: 0; height: 100%; background: var(--bg); color: var(--text); font-family: 'Segoe UI', system-ui, -apple-system, sans-serif; overflow: hidden; }}
  .app {{ display: grid; grid-template-rows: auto 1fr; height: 100vh; }}
  .toolbar {{
    display: flex; flex-wrap: wrap; align-items: center; gap: 8px;
    padding: 9px 14px; background: var(--panel); border-bottom: 1px solid var(--border);
  }}
  .brand {{ font-weight: 800; font-size: 14px; letter-spacing: .04em; color: #fff; margin-right: 4px; }}
  .brand span {{ color: var(--cyan); }}
  .view-switch {{
    display: inline-flex; background: #0f172a; border: 1px solid #334155; border-radius: 8px; padding: 2px; gap: 2px;
  }}
  .view-btn {{
    border: none; background: transparent; color: var(--muted); padding: 4px 10px;
    border-radius: 6px; font-size: 12px; font-weight: 700; cursor: pointer; transition: all .15s ease;
  }}
  .view-btn:hover {{ color: #fff; }}
  .view-btn.active {{ background: #f59e0b; color: #0f172a; }}
  .svg-view {{ display: none; }}
  .svg-view.active {{ display: block; }}
  .filters {{ display: flex; flex-wrap: wrap; gap: 5px; flex: 1; }}
  .pill {{
    border: 1px solid #334155; background: #1e293b; color: #cbd5e1;
    padding: 5px 10px; border-radius: 999px; font-size: 12px; font-weight: 600; cursor: pointer;
    transition: all .15s ease;
  }}
  .pill:hover {{ border-color: var(--cyan); color: #fff; }}
  .pill.active {{ background: #0284c7; border-color: #38bdf8; color: #fff; }}
  .controls {{ display: flex; gap: 6px; align-items: center; flex-wrap: wrap; }}
  .btn {{
    border: 1px solid #334155; background: #1e293b; color: #e2e8f0;
    padding: 5px 10px; border-radius: 6px; font-size: 12px; font-weight: 700; cursor: pointer;
  }}
  .btn:hover {{ border-color: var(--cyan); }}
  .btn.toggle-on {{ background: #064e3b; border-color: var(--green); color: #a7f3d0; }}
  .prog-pill {{
    background: #0f172a; border: 1px solid #334155; border-radius: 999px;
    padding: 4px 10px; font-size: 12px; font-weight: 700; color: var(--cyan); font-family: Consolas, monospace;
  }}
  .main {{ display: grid; grid-template-columns: 1fr 400px; min-height: 0; }}
  .main.collapsed {{ grid-template-columns: 1fr 0px; }}
  .viewport {{ position: relative; overflow: hidden; background: #0f172a; cursor: grab; user-select: none; }}
  .viewport:active {{ cursor: grabbing; }}
  .stage {{ position: absolute; top: 0; left: 0; transform-origin: 0 0; will-change: transform; }}
  .stage.animate {{ transition: transform .28s cubic-bezier(.2,.8,.2,1); }}
  .stage svg {{ display: block; border-radius: 4px; box-shadow: 0 20px 50px rgba(0,0,0,.55); }}

  .stage svg g[data-group] {{ transition: opacity .18s ease, filter .15s ease; }}
  .stage.filtering svg g[data-group] {{ opacity: 0.14; }}
  .stage.filtering svg g[data-group="mcu"],
  .stage.filtering svg g.highlighted {{ opacity: 1 !important; }}

  .stage svg g.checkable {{ cursor: pointer; }}
  .stage svg g.checkable:hover {{ filter: drop-shadow(0 0 6px rgba(2, 132, 199, 0.9)); }}
  .stage svg g.is-hovered {{ filter: drop-shadow(0 0 8px rgba(245, 158, 11, 1)) !important; opacity: 1 !important; }}
  .stage.dim-done svg g.is-done {{ opacity: 0.2 !important; }}
  .stage:not(.dim-done) svg g.is-done {{ filter: drop-shadow(0 0 4px rgba(16, 185, 129, 0.9)); }}

  .sidebar {{
    background: var(--panel); border-left: 1px solid var(--border);
    display: flex; flex-direction: column; min-height: 0;
  }}
  .main.collapsed .sidebar {{ display: none; }}
  .tabs {{ display: grid; grid-template-columns: 1fr 1fr 1fr; border-bottom: 1px solid var(--border); background: #0f172a; }}
  .tab-btn {{
    background: transparent; border: none; border-bottom: 2px solid transparent;
    color: var(--muted); padding: 10px 6px; font-size: 12px; font-weight: 700; cursor: pointer;
  }}
  .tab-btn.active {{ color: var(--cyan); border-bottom-color: var(--cyan); background: #111c33; }}
  .side-scroll {{ overflow-y: auto; padding: 12px; flex: 1; display: flex; flex-direction: column; gap: 9px; }}
  .side-head {{ display: flex; justify-content: space-between; align-items: center; font-size: 12px; color: var(--muted); padding-bottom: 4px; }}
  .cat-title {{
    font-size: 11px; font-weight: 800; text-transform: uppercase; letter-spacing: .06em;
    color: var(--gold); margin: 6px 0 3px 0;
  }}
  .check-row {{
    display: flex; gap: 8px; align-items: flex-start; padding: 7px 8px; border-radius: 6px;
    background: #0f172a; border: 1px solid #1e293b; font-size: 12.2px; line-height: 1.35; cursor: pointer;
    transition: border-color .15s ease, opacity .15s ease;
  }}
  .check-row:hover {{ border-color: var(--cyan); }}
  .check-row input {{ margin-top: 2px; accent-color: var(--green); flex-shrink: 0; }}
  .check-row.done {{ opacity: 0.52; border-color: #065f46; }}
  .check-row.done .lbl {{ text-decoration: line-through; color: var(--muted); }}
  .qty {{
    background: #1e293b; color: var(--cyan); font-family: Consolas, monospace; font-size: 11px;
    font-weight: 800; padding: 1px 6px; border-radius: 4px; flex-shrink: 0;
  }}
  .subnote {{ display: block; font-size: 11px; color: var(--muted); margin-top: 2px; }}
  .zoom-badge {{ font-family: Consolas, monospace; font-size: 12px; color: var(--cyan); min-width: 42px; text-align: center; }}
  .hint-bar {{
    position: absolute; bottom: 10px; left: 12px; background: rgba(15, 23, 42, 0.9);
    border: 1px solid #334155; border-radius: 6px; padding: 6px 10px; font-size: 11.5px; color: #cbd5e1;
    pointer-events: none;
  }}
  @media (max-width: 1024px) {{
    .main {{ grid-template-columns: 1fr; grid-template-rows: 1fr 270px; }}
    .sidebar {{ border-left: none; border-top: 1px solid var(--border); }}
  }}
</style>
</head>
<body>
<div class="app">
  <header class="toolbar">
    <div class="brand">IRON MAN <span>MASK</span></div>
    <div class="view-switch" id="viewSwitch" role="tablist" aria-label="Schematic view">
      <button class="view-btn active" data-view="eda" role="tab">Altium Schematic (EDA)</button>
      <button class="view-btn" data-view="phys" role="tab">Module View (Pads 1–40)</button>
    </div>
    <div class="filters" id="filters">
      <button class="pill active" data-filter="all">Full Sheet</button>
      <button class="pill" data-filter="power">Hinge &amp; Pads 1–3</button>
      <button class="pill" data-filter="usb">USB (J2)</button>
      <button class="pill" data-filter="imu">IMU (U3)</button>
      <button class="pill" data-filter="display">Display (U2)</button>
      <button class="pill" data-filter="eyes">Eyes (Q1–Q4)</button>
    </div>
    <div class="controls">
      <span class="prog-pill" id="progPill">0 / 0 done</span>
      <button class="btn toggle-on" id="toggleDim" title="Dim already soldered parts &amp; wires">Dim completed</button>
      <button class="btn" id="zoomOut">−</button>
      <span class="zoom-badge" id="zoomLabel">100%</span>
      <button class="btn" id="zoomIn">+</button>
      <button class="btn" id="zoomFit">Fit</button>
      <button class="btn" id="toggleSide">List</button>
    </div>
  </header>

  <div class="main" id="mainGrid">
    <div class="viewport" id="viewport">
      <div class="stage dim-done" id="stage">
        <div class="svg-view active" id="viewEda">{eda_svg}</div>
        <div class="svg-view" id="viewPhys">{phys_embedded}</div>
      </div>
      <div class="hint-bar">Click wires &amp; components in the schematic or list to check off · Switch view at top · Scroll wheel = zoom</div>
    </div>

    <aside class="sidebar">
      <div class="tabs">
        <button class="tab-btn active" data-tab="wires">Connections</button>
        <button class="tab-btn" data-tab="comps">Parts (R1–R19)</button>
        <button class="tab-btn" data-tab="checks">Checklist</button>
      </div>
      <div class="side-scroll" id="sideScroll"></div>
    </aside>
  </div>
</div>

<script>
(() => {{
  const WIRES = {json.dumps(wires, ensure_ascii=False)};
  const COMPONENTS = {json.dumps(components, ensure_ascii=False)};
  const CHECKS = {json.dumps(checks, ensure_ascii=False)};
  const GROUP_BOXES = {json.dumps(group_boxes)};
  const SVG_W = {W}, SVG_H = {H};

  const viewport = document.getElementById('viewport');
  const stage = document.getElementById('stage');
  const zoomLabel = document.getElementById('zoomLabel');
  const mainGrid = document.getElementById('mainGrid');
  const sideScroll = document.getElementById('sideScroll');
  const progPill = document.getElementById('progPill');
  const toggleDimBtn = document.getElementById('toggleDim');

  const STORAGE_KEY = "ironman_mask_eda_tracker_v4";
  const VIEW_KEY = "ironman_mask_view_v1";
  let doneMap = JSON.parse(localStorage.getItem(STORAGE_KEY) || "{{}}");
  let activeTab = "wires";
  let activeFilter = "all";
  let activeView = (location.hash === "#phys") ? "phys" : (location.hash === "#eda" ? "eda" : (localStorage.getItem(VIEW_KEY) || "eda"));
  let dimDone = true;

  const viewEda = document.getElementById('viewEda');
  const viewPhys = document.getElementById('viewPhys');

  let scale = 0.5, tx = 16, ty = 16, dragging = false, moved = false, sx = 0, sy = 0;

  function activeBox(filterName) {{
    const boxes = GROUP_BOXES[activeView] || GROUP_BOXES.eda;
    return boxes[filterName] || boxes.all;
  }}

  function setView(v, animate = false) {{
    activeView = (v === "phys") ? "phys" : "eda";
    localStorage.setItem(VIEW_KEY, activeView);
    viewEda.classList.toggle('active', activeView === "eda");
    viewPhys.classList.toggle('active', activeView === "phys");
    document.querySelectorAll('.view-btn').forEach(b => b.classList.toggle('active', b.dataset.view === activeView));
    fitBox(activeBox(activeFilter), animate);
  }}

  function applyTransform(animate = false) {{
    stage.classList.toggle('animate', animate);
    stage.style.transform = `translate(${{tx}}px, ${{ty}}px) scale(${{scale}})`;
    zoomLabel.textContent = `${{Math.round(scale * 100)}}%`;
  }}

  function fitBox(box, animate = true) {{
    const r = viewport.getBoundingClientRect();
    const [bx, by, bw, bh] = box;
    const pad = 28;
    scale = Math.min((r.width - pad) / bw, (r.height - pad) / bh);
    scale = Math.max(0.2, Math.min(2.2, scale));
    tx = (r.width - bw * scale) / 2 - bx * scale;
    ty = (r.height - bh * scale) / 2 - by * scale;
    applyTransform(animate);
  }}

  viewport.addEventListener('wheel', (e) => {{
    e.preventDefault();
    const r = viewport.getBoundingClientRect();
    const mx = e.clientX - r.left, my = e.clientY - r.top;
    const next = Math.max(0.2, Math.min(4.0, scale * (e.deltaY < 0 ? 1.12 : 0.89)));
    tx = mx - (mx - tx) * (next / scale);
    ty = my - (my - ty) * (next / scale);
    scale = next;
    applyTransform(false);
  }}, {{ passive: false }});

  viewport.addEventListener('mousedown', (e) => {{
    dragging = true; moved = false; sx = e.clientX - tx; sy = e.clientY - ty;
  }});
  window.addEventListener('mousemove', (e) => {{
    if (!dragging) return;
    if (Math.abs(e.clientX - sx - tx) > 3 || Math.abs(e.clientY - sy - ty) > 3) moved = true;
    tx = e.clientX - sx; ty = e.clientY - sy;
    applyTransform(false);
  }});
  window.addEventListener('mouseup', () => {{ dragging = false; }});

  document.getElementById('zoomIn').onclick = () => {{
    const r = viewport.getBoundingClientRect();
    const next = Math.min(4.0, scale * 1.2);
    tx = r.width/2 - (r.width/2 - tx) * (next / scale);
    ty = r.height/2 - (r.height/2 - ty) * (next / scale);
    scale = next; applyTransform(true);
  }};
  document.getElementById('zoomOut').onclick = () => {{
    const r = viewport.getBoundingClientRect();
    const next = Math.max(0.2, scale / 1.2);
    tx = r.width/2 - (r.width/2 - tx) * (next / scale);
    ty = r.height/2 - (r.height/2 - ty) * (next / scale);
    scale = next; applyTransform(true);
  }};
  document.getElementById('zoomFit').onclick = () => fitBox(activeBox("all"), true);
  document.getElementById('toggleSide').onclick = () => {{
    mainGrid.classList.toggle('collapsed');
    setTimeout(() => fitBox(activeBox(activeFilter), true), 60);
  }};

  document.getElementById('viewSwitch').addEventListener('click', (e) => {{
    const btn = e.target.closest('.view-btn');
    if (!btn) return;
    setView(btn.dataset.view, true);
  }});

  toggleDimBtn.onclick = () => {{
    dimDone = !dimDone;
    stage.classList.toggle('dim-done', dimDone);
    toggleDimBtn.classList.toggle('toggle-on', dimDone);
  }};

  document.getElementById('filters').addEventListener('click', (e) => {{
    const btn = e.target.closest('.pill');
    if (!btn) return;
    document.querySelectorAll('.pill').forEach(p => p.classList.remove('active'));
    btn.classList.add('active');
    activeFilter = btn.dataset.filter;
    stage.querySelectorAll('g[data-group]').forEach(g => g.classList.remove('highlighted'));
    if (activeFilter === 'all') {{
      stage.classList.remove('filtering');
      fitBox(activeBox("all"), true);
    }} else {{
      stage.classList.add('filtering');
      stage.querySelectorAll(`g[data-group="${{activeFilter}}"]`).forEach(g => g.classList.add('highlighted'));
      fitBox(activeBox(activeFilter), true);
    }}
  }});

  stage.addEventListener('click', (e) => {{
    if (moved) return;
    const g = e.target.closest('g[data-item]');
    if (!g) return;
    const id = g.dataset.item;
    if (!id) return;
    doneMap[id] = !doneMap[id];
    saveAndSync();
  }});

  function syncSvgClasses() {{
    stage.querySelectorAll('g[data-item]').forEach(g => {{
      const id = g.dataset.item;
      g.classList.toggle('is-done', !!doneMap[id]);
    }});
    const uniqueIds = new Set([...WIRES, ...COMPONENTS].map(x => x.id));
    let doneCount = 0;
    uniqueIds.forEach(id => {{ if (doneMap[id]) doneCount++; }});
    progPill.textContent = `${{doneCount}} / ${{uniqueIds.size}} done`;
  }}

  function hoverItem(id, on) {{
    if (!id) return;
    stage.querySelectorAll(`g[data-item="${{id}}"]`).forEach(g => g.classList.toggle('is-hovered', on));
  }}

  function renderSidebar() {{
    sideScroll.innerHTML = "";
    const head = document.createElement('div');
    head.className = 'side-head';
    let list = activeTab === "wires" ? WIRES : (activeTab === "comps" ? COMPONENTS : CHECKS);
    const doneN = list.filter(x => !!doneMap[x.id]).length;
    head.innerHTML = `<span><b>${{doneN}} / ${{list.length}}</b> checked</span><button class="btn" id="resetBtn" style="padding:2px 8px;font-size:11px;">Reset all</button>`;
    sideScroll.appendChild(head);
    head.querySelector('#resetBtn').onclick = () => {{
      doneMap = {{}};
      localStorage.removeItem(STORAGE_KEY);
      saveAndSync();
    }};

    if (activeTab === "wires") {{
      let lastCat = "";
      WIRES.forEach(item => {{
        if (item.cat !== lastCat) {{
          lastCat = item.cat;
          const h = document.createElement('div');
          h.className = 'cat-title';
          h.textContent = lastCat;
          sideScroll.appendChild(h);
        }}
        sideScroll.appendChild(makeRow(item.id, item.label, null, null));
      }});
    }} else if (activeTab === "comps") {{
      COMPONENTS.forEach(item => {{
        sideScroll.appendChild(makeRow(item.id, item.label, item.qty, item.note));
      }});
    }} else {{
      CHECKS.forEach((item, idx) => {{
        sideScroll.appendChild(makeRow(item.id, `${{idx + 1}}. ${{item.label}}`, null, null));
      }});
    }}
  }}

  function makeRow(id, label, qty, note) {{
    const row = document.createElement('label');
    row.className = 'check-row' + (doneMap[id] ? ' done' : '');
    const chk = document.createElement('input');
    chk.type = 'checkbox';
    chk.checked = !!doneMap[id];
    chk.onchange = () => {{
      doneMap[id] = chk.checked;
      saveAndSync();
    }};
    row.appendChild(chk);
    if (qty) {{
      const q = document.createElement('span');
      q.className = 'qty';
      q.textContent = qty;
      row.appendChild(q);
    }}
    const txt = document.createElement('div');
    txt.innerHTML = `<span class="lbl">${{label}}</span>${{note ? `<span class="subnote">${{note}}</span>` : ''}}`;
    row.appendChild(txt);
    row.addEventListener('mouseenter', () => hoverItem(id, true));
    row.addEventListener('mouseleave', () => hoverItem(id, false));
    return row;
  }}

  function saveAndSync() {{
    localStorage.setItem(STORAGE_KEY, JSON.stringify(doneMap));
    syncSvgClasses();
    renderSidebar();
  }}

  document.querySelectorAll('.tab-btn').forEach(btn => {{
    btn.onclick = () => {{
      document.querySelectorAll('.tab-btn').forEach(b => b.classList.remove('active'));
      btn.classList.add('active');
      activeTab = btn.dataset.tab;
      renderSidebar();
    }};
  }});

  window.addEventListener('resize', () => fitBox(activeBox(activeFilter), false));
  saveAndSync();
  setView(activeView, false);
}})();
</script>
</body>
</html>
"""


def main() -> None:
    builder = EdaSvg()
    eda_svg = builder.build_svg()
    OUT_SVG.parent.mkdir(parents=True, exist_ok=True)
    OUT_SVG.write_text(eda_svg, encoding="utf-8")
    phys_svg = PHYS_SVG.read_text(encoding="utf-8") if PHYS_SVG.exists() else ""
    OUT_HTML.parent.mkdir(parents=True, exist_ok=True)
    OUT_HTML.write_text(build_interactive_html(eda_svg, phys_svg), encoding="utf-8")
    print(f"Wrote {OUT_SVG} ({len(eda_svg)} bytes)")
    print(f"Wrote {OUT_HTML} (with dual views: EDA + {'Physical' if phys_svg else 'no-phys'})")


if __name__ == "__main__":
    main()
