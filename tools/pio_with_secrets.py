#!/usr/bin/env python3
"""Run PlatformIO with the OTA password loaded from the local .env file.

The value is passed only through the child process environment. It is not
written to the command line, the terminal output or any tracked file.
"""
import os
import pathlib
import shutil
import subprocess
import sys

PROJECT = "helmet-hud"


def secrets_dir():
    explicit = os.environ.get("THENEXTVISION_SECRETS_DIR")
    if explicit:
        return pathlib.Path(explicit).expanduser()
    roots = []
    for name in ("THENEXTVISION_ONEDRIVE", "OneDrive", "OneDriveConsumer", "OneDriveCommercial"):
        value = os.environ.get(name)
        if value:
            candidate = pathlib.Path(value).expanduser()
            if candidate not in roots:
                roots.append(candidate)
    home = pathlib.Path.home()
    if home / "OneDrive" not in roots:
        roots.append(home / "OneDrive")
    for root in roots:
        candidate = root / "Mikrocontroller" / "Secrets"
        if candidate.is_dir():
            return candidate
    return roots[0] / "Mikrocontroller" / "Secrets"


def read_values(path):
    values = {}
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "=" not in line:
            raise SystemExit("%s:%d: expected KEY=value" % (path, number))
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip()
    return values


def main():
    source = secrets_dir() / (PROJECT + ".env")
    if not source.is_file():
        print("Secrets file not found: %s" % source, file=sys.stderr)
        print("Set THENEXTVISION_SECRETS_DIR to the folder that holds the .env file.", file=sys.stderr)
        return 1
    ota = read_values(source).get("OTA_PASSWORD", "")
    if len(ota) < 8 or any(ord(c) < 33 or ord(c) > 126 for c in ota):
        print("%s: OTA_PASSWORD is missing or invalid" % source, file=sys.stderr)
        return 1
    pio = shutil.which("pio") or shutil.which("pio.exe")
    if not pio:
        print("PlatformIO (pio) was not found in PATH.", file=sys.stderr)
        return 1
    env = dict(os.environ)
    env["THENEXTVISION_OTA_PASSWORD"] = ota
    return subprocess.call([pio] + sys.argv[1:], env=env)


if __name__ == "__main__":
    raise SystemExit(main())
