# PlayStation Portal Temporary Root (ESP32-C3)

Standalone ESP32-C3 firmware that achieves **temporary (RAM-only) root** and wireless ADB on the PlayStation Portal over an isolated WiFi AP (`PSPortalJailbreak`, `192.168.4.1`) with local DNS, SNTP, HTTP/HTTPS, and an optional flash partition for a launcher APK. Rebooting the Portal returns it to stock.

## Firmware Compatibility

- **5.1.0:** Verified working (original signature fast path preserved).
- **6.x.x:** Likely works (unverified).
- **7.3.0:** Runtime kernel-layout discovery added 2026-12-22 (banner /
  `init_task` / `selinux_state` scan); **not yet hardware-verified** on 7.3.0.
- **Higher firmware:** May require new exploration work.

When building for a tester, pass `--adbkey <tester-adbkey.pub>` (or have the
tester build/flash locally) so the tester's host ADB key is the one injected
into `/data/misc/adb/adb_keys`.

## Hardware & Prerequisites

- **Board:** ESP32-C3 dev board with 4 MB flash (DIO 80 MHz) + data USB cable
- **Host:** [ESP-IDF v6.1](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32c3/get-started/), Python 3, OpenSSL, and `~/.android/adbkey.pub` (created by `adb start-server`, or pass `--adbkey <path>`)

## Build & Flash

```bash
# Standard build + flash
python3 tools/build_and_flash.py --port <PORT>

# Build + flash with bundled Vulcan launcher APK (0x300000)
python3 tools/build_and_flash.py --apk --port <PORT>

# Build only (no board attached)
python3 tools/build_and_flash.py --no-flash
```

`build_and_flash.py` performs:
1. `tools/make_certs.py` — fetches the mitmproxy v12.3.1 intermediate chain into `.cache/` (SHA-256 verified, never committed; pass `--chain <path>` for offline builds) and mints a fresh 365-day P-256 leaf (backdated 2 days) into `certs/`.
2. `tools/make_web_content.py` — embeds `www/`, `payloads/info.json.jwt`, and `certs/` into `main/generated/web_content.{c,h}`, injecting your local `~/.android/adbkey.pub` at build time.
3. `idf.py build` and `idf.py flash` (plus `esptool write_flash 0x300000` when `--apk` is passed).

### Flashing Prebuilt Binaries

| Address | File |
|---|---|
| `0x0` | `bootloader.bin` |
| `0x8000` | `partition-table.bin` |
| `0x10000` | `esp32_psportal.bin` |
| `0x300000` *(optional)* | `vulcan-launcher.apk` |

## Usage

1. Power the ESP32-C3 and join WiFi network **`PSPortalJailbreak`** (open, no internet).
2. Open **Settings → System → Software Update**, then tap **View details**.
3. Wait for the page to complete. Status page for diagnostics: `http://192.168.4.1/`.
4. Connect from a host on the same AP:
   ```bash
   adb connect 192.168.4.2:5555
   ```

All changes on the target device are RAM-only and revert on reboot.

## Configuration

Run `idf.py menuconfig` → *PS Portal Jailbreak device*:

| Option | Default | Notes |
|---|---|---|
| `PSPP_AP_SSID` | `PSPortalJailbreak` | SoftAP SSID |
| `PSPP_AP_PASSWORD` | *(empty = open)* | 8–63 chars enables WPA2-PSK |
| `PSPP_AP_CHANNEL` | `1` | 2.4 GHz channel |
| `PSPP_MAX_CLIENTS` | `4` | Max concurrent stations |
| `PSPP_TX_POWER_QDBM` | `34` (8.5 dBm) | Kept low to avoid RF distortion on SuperMini boards |

## Layout

- `main/` — SoftAP (`wifi_ap.c`), DNS responder (`dns_server.c`), SNTP responder (`ntp_server.c`), HTTP/HTTPS server (`http_server.c`), APK flash-partition reader (`apk_store.c`).
- `tools/` — certificate generator (`make_certs.py`), asset embedder (`make_web_content.py`), build/flash driver (`build_and_flash.py`).
- `www/` — static web assets and prebuilt payloads (`__ADB_PUB_KEY__` injected at build time).
- `payloads/` — update manifest JWT.
