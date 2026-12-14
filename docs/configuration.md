# Configuration and local secrets

This repository contains no device credentials. The access-point SSID and
password are generated per device and stored outside the repository.

## Secrets location

`tools/install_secrets.py` reads the project `.env` file from the first
available location:

1. `THENEXTVISION_SECRETS_DIR` environment variable (portable override)
2. OneDrive root from `THENEXTVISION_ONEDRIVE`, `OneDrive`,
   `OneDriveConsumer` or `OneDriveCommercial`, then
   `<root>/Mikrocontroller/Secrets`
3. `%USERPROFILE%\OneDrive\Mikrocontroller\Secrets`

The scripts use no fixed user path. OneDrive usually sets these variables on
Windows, so a second machine works without extra configuration.

The file uses one `KEY=value` pair per line:

```text
AP_SSID=Helmet-HUD
AP_PASSWORD=<your access-point password>
OTA_PASSWORD=<your OTA password>
```

`AP_PASSWORD` must have 8 to 63 visible ASCII characters. `OTA_PASSWORD` must
have 8 to 64 visible ASCII characters without spaces. Do not reuse the same
value for both.

## Generate the header

```sh
python tools/install_secrets.py
```

The script writes `include/secrets.h`, which is ignored by Git. The repository
contains only `include/secrets.example.h`; its placeholders are unquoted on
purpose, so an unedited copy fails to compile instead of starting an access
point with a known password.

## OTA uploads

The OTA password is entered in the web app for each session. PlatformIO reads
the same value from the environment:

```sh
python tools/pio_with_secrets.py run -e mask_esp32s3_ota -t upload
```

The wrapper reads `OTA_PASSWORD` from the same `.env` file and passes it only
in the child process environment. The value does not appear in the command
line, the shell history or the terminal output. There is no built-in default
OTA password and no automatic fallback.

## New machine

1. Clone the repository.
2. Install PlatformIO. The native simulator also needs SDL2 and a host compiler.
3. Wait until OneDrive has synced `Mikrocontroller/Secrets`, or point
   `THENEXTVISION_SECRETS_DIR` to an existing store.
4. Run `python tools/install_secrets.py`.
5. Run `pio run -e mask_esp32s3`.

Rotating a password means editing the `.env` file, running the installer again
and flashing the new firmware. Devices that still run older firmware keep the
credentials that were compiled into that firmware.
