# qLiteOut-s2 — PlayStation Portal Temporary Root (ESP32-S2 Mini)

ESP32-S2 Mini port of the standalone PlayStation Portal temporary-root firmware. It hosts an isolated Wi-Fi access point (`PSPortalJailbreak`, gateway `192.168.4.1`) with local DNS, SNTP and HTTP/HTTPS services, and optionally stores the Vulcan launcher APK in flash.

The payload provides **temporary, RAM-only root access** and enables wireless ADB on supported PlayStation Portal firmware. Rebooting the Portal returns it to its original state.

> **Port status:** The build script targets **ESP32-S2**. The project is a port, and functionality on ESP32-S2 Mini has not been independently verified by this README. Verify the firmware revision and actual behavior before treating a feature as confirmed.

## Compatibility

### Hardware
- **Target board:** LOLIN S2 Mini or compatible ESP32-S2 Mini with **4 MB flash**.
- **Connection:** USB data cable to the board's native USB (USB-OTG) connector.
- **USB console:** ESP32-S2 uses USB CDC on GPIO19/GPIO20; unlike ESP32-C3, it does not have the same integrated USB-Serial-JTAG peripheral.
- **Wi-Fi:** 2.4 GHz access point.

### PlayStation Portal firmware

| Portal version | Project status |
| --- | --- |
| 5.1.0 | Verified by the original firmware implementation; verify again on this S2 port. |
| 6.x.x | Potentially compatible; unverified. |
| 7.3.0 | Experimental work in [`7_3_0_WIP/`](7_3_0_WIP/); not a confirmed full-root release. |
| Other versions | Not confirmed. May require additional research. |

## Requirements

- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s2/get-started/) (the project previously used v6.1; match your installed IDF to the source).
- Python 3 and OpenSSL.
- An ADB host key, normally `~/.android/adbkey.pub`. Generate it with `adb start-server` if needed.
- A serial/USB device port for flashing.

## Build and flash

Clone the project and run the supplied build helper:

```bash
git clone https://github.com/amariscalc/qLiteOut-s2.git
cd qLiteOut-s2

# Build without a connected board
python3 tools/build_and_flash.py --no-flash

# Build and flash using the S2 Mini USB port
python3 tools/build_and_flash.py --port <PORT>

# Build and flash with the optional launcher APK
python3 tools/build_and_flash.py --apk --port <PORT>

# Inject a specific tester's ADB public key
python3 tools/build_and_flash.py --adbkey /path/to/adbkey.pub --port <PORT>
```

Replace `<PORT>` with your device, such as `COM8` on Windows or `/dev/ttyACM0` on Linux. The actual port varies by system and USB mode.

On the first build, `tools/build_and_flash.py` selects `esp32s2` with `idf.py set-target`. It generates certificates, embeds the web assets and ADB public key, compiles with ESP-IDF and flashes the firmware. With `--apk`, it additionally verifies and flashes the optional Vulcan launcher APK.

**Important for an existing build directory:** If this checkout was previously built for ESP32-C3, remove stale build configuration or explicitly run `idf.py set-target esp32s2` in the ESP-IDF environment before rebuilding. The helper selects the target automatically only when no `sdkconfig` exists.

### Native USB flashing (S2 Mini)

If the board is not detected, enter download mode using its **BOOT** and **RESET** buttons: hold BOOT, press and release RESET, then release BOOT. Recheck which port appears. After flashing, the USB CDC console may enumerate with a different port; a USB connection does not by itself guarantee that the application is running.

For logs, after flashing and with ESP-IDF active:

```bash
idf.py -p <PORT> monitor
```

If `monitor` cannot open the port after reboot, recheck the USB CDC configuration and the port assigned by the operating system.

### Optional APK and flash layout

This repository's 4 MB partition layout is defined in [`partitions.csv`](partitions.csv).

| Flash offset | Contents |
| --- | --- |
| `0x0` | ESP32-S2 bootloader output |
| `0x8000` | Partition table |
| `0x10000` | Application image |
| `0x300000` | Optional `vulcan-launcher.apk` |

Prefer `idf.py flash` or the helper for normal flashing instead of manually guessing which generated binary files to use. The optional APK partition can remain empty. The APK version and SHA-256 are pinned by `tools/build_and_flash.py`.

## Usage

1. Power the ESP32-S2 Mini and wait for its `PSPortalJailbreak` Wi-Fi network.
2. Connect the PlayStation Portal to that isolated network (no internet access).
3. On the Portal open **Settings → System → Software Update → View details**.
4. Let the local update-details page complete. For basic diagnostics, open `http://192.168.4.1/` on a device connected to the same AP.
5. On a host connected to the same AP, attempt the wireless ADB connection:

   ```bash
   adb connect 192.168.4.2:5555
   adb devices
   ```

Use the matching ADB public key when generating the payload. ADB availability depends on the Portal version and whether the payload ran successfully.

**Scope:** Root changes on the Portal are temporary and revert when it reboots. Flashing the ESP32-S2 Mini, however, changes the board's persistent flash.

## Configuration

Use `idf.py menuconfig` → **PS Portal Jailbreak device**.

| Option | Default | Description |
| --- | --- | --- |
| `PSPP_AP_SSID` | `PSPortalJailbreak` | Wi-Fi access-point name |
| `PSPP_AP_PASSWORD` | Empty | Open AP by default; 8–63 characters enables WPA2-PSK |
| `PSPP_AP_CHANNEL` | `1` | 2.4 GHz channel |
| `PSPP_MAX_CLIENTS` | `4` | Maximum associated clients |
| `PSPP_TX_POWER_QDBM` | `34` | Transmit power in 0.25 dBm units (34 = 8.5 dBm) |

The transmit-power setting is inherited from the earlier ESP32-C3 implementation. Its RF performance recommendations have **not** been validated for every ESP32-S2 Mini board.

## Repository layout

- [`main/`](main/) — ESP-IDF application, Wi-Fi AP, DNS, SNTP, HTTP/HTTPS and APK partition support.
- [`tools/`](tools/) — `build_and_flash.py`, certificate generation and web-content embedding.
- [`www/`](www/) — Hosted web interface and payload assets.
- [`payloads/`](payloads/) — Update manifest and related payload data.
- [`7_3_0_WIP/`](7_3_0_WIP/) — Experimental work for Portal 7.3.0.
- [`sdkconfig.defaults`](sdkconfig.defaults) — ESP-IDF defaults, including native USB CDC settings.
- [`partitions.csv`](partitions.csv) — 4 MB partition map.

## Notes for maintainers

The main build helper and optional APK flashing command now target `esp32s2`. Some inherited comments in `CMakeLists.txt`, `sdkconfig.defaults`, `partitions.csv`, `main/Kconfig.projbuild` and the helper still mention ESP32-C3. Those comments are legacy documentation, **not** a request to change the build target back to ESP32-C3. Test the port before publishing confirmed S2-specific compatibility claims.

## Credits and disclaimer

Special thanks to **[@sy1ens](https://x.com/sy1ens)**, the original author of qLiteOut, for the research, development, time and effort behind the project. All credit for the original implementation goes to its author.

This repository is an independent ESP32-S2 Mini port maintained by [amariscalc](https://github.com/amariscalc). This is a community research project, not an official Sony product. Use only on devices you own or are authorized to test.
