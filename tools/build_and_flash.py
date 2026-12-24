#!/usr/bin/env python3
"""One-command build (+ optional flash) of the ESP32-C3 firmware.

    python3 tools/build_and_flash.py                 # build + flash
    python3 tools/build_and_flash.py --no-flash      # build only
    python3 tools/build_and_flash.py --apk           # also bundle Vulcan
                                                     # launcher APK
    python3 tools/build_and_flash.py --port /dev/cu.usbserial-XXXX

Pipeline:
  1. tools/make_certs.py        -> certs/ (fresh 365-day leaf per build)
  2. (default)  embed www/ (injecting local ~/.android/adbkey.pub)
     (--apk)    stage build/www_variant/ using prebuilt root_adb_payload_apk.js
                and patched ROOT_DEX_SIZE
  3. tools/make_web_content.py  -> main/generated/web_content.{c,h}
  4. idf.py build               (set-target esp32c3 on first run)
  5. idf.py flash               (unless --no-flash)
  6. (--apk) esptool write_flash 0x300000 <apk>

APK pin: Vulcan v0.37.1 from
https://github.com/krishnanunnir/vulcan-launcher/releases/tag/v0.37.1,
verified against the release's SHA256SUMS and the pinned SHA-256 below.
Pass --apk-path to use a local file instead of downloading (still verified).

Requires ESP-IDF (export.sh sourced, or discovered at $IDF_PATH /
~/esp/esp-idf and re-exec'd through).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent          # tools/
PROJ = HERE.parent                              # project root
REPO = PROJ                                     # standalone repo root

VULCAN_VERSION = "v0.37.1"
VULCAN_BASE = (f"https://github.com/krishnanunnir/vulcan-launcher"
               f"/releases/download/{VULCAN_VERSION}")
VULCAN_APK_URL = f"{VULCAN_BASE}/vulcan-launcher.apk"
VULCAN_SUMS_URL = f"{VULCAN_BASE}/SHA256SUMS"
VULCAN_SHA256 = ("34367f055229ee9255186e8de9e588a142f1c1900834c71e0b0f41932d96184e")

APK_PARTITION_OFFSET = 0x300000

CACHE = PROJ / ".cache"


def run(cmd, **kw) -> None:
    print("+", " ".join(str(x) for x in cmd), flush=True)
    subprocess.run([str(x) for x in cmd], check=True, **kw)


def ensure_idf_env() -> None:
    """Re-exec through export.sh when the IDF environment isn't active."""
    idf_path = os.environ.get("IDF_PATH")
    if idf_path and shutil.which("idf.py"):
        return
    candidates = [Path(idf_path)] if idf_path else []
    candidates += [Path.home() / "esp" / "esp-idf", Path.home() / "esp" / "esp-idf-master"]
    for cand in candidates:
        export = cand / "export.sh"
        if export.exists():
            inner = " ".join([sys.executable, str(HERE / "build_and_flash.py"),
                              *sys.argv[1:]])
            os.execvp("bash", ["bash", "-c",
                               f"source {export} >/dev/null && exec {inner}"])
    sys.exit("ESP-IDF not found. Set IDF_PATH or install to ~/esp/esp-idf.")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def get_apk(apk_path: str | None) -> Path:
    """Return a verified local path to the launcher APK."""
    if apk_path:
        apk = Path(apk_path)
    else:
        CACHE.mkdir(exist_ok=True)
        apk = CACHE / "vulcan-launcher.apk"
        if not apk.exists():
            print(f"downloading Vulcan {VULCAN_VERSION} ...")
            urllib.request.urlretrieve(VULCAN_APK_URL, apk)

    got = sha256_file(apk)
    if got != VULCAN_SHA256:
        sys.exit(f"APK sha256 mismatch!\n  want {VULCAN_SHA256}\n  got  {got}\n"
                 f"  ({apk})")
    # Cross-check against the release's SHA256SUMS when downloading fresh.
    if not apk_path:
        try:
            sums = urllib.request.urlopen(VULCAN_SUMS_URL, timeout=30).read().decode()
            upstream = sums.split()[0]
            if upstream != VULCAN_SHA256:
                print(f"WARNING: upstream SHA256SUMS ({upstream}) differs from "
                      f"the pinned hash; trusting the pin.")
        except Exception as e:  # noqa: BLE001 - network hiccup must not block
            print(f"NOTE: could not fetch upstream SHA256SUMS ({e}); "
                  f"pin verified locally.")
    print(f"APK ok: {apk} ({apk.stat().st_size} bytes)")
    return apk


def stage_apk_variant() -> tuple[Path, int]:
    """Stage build/www_variant using prebuilt www/root_adb_payload_apk.js;
    return (staged dir, dex size)."""
    variant = PROJ / "build" / "www_variant"
    variant.mkdir(parents=True, exist_ok=True)

    apk_payload = REPO / "www" / "root_adb_payload_apk.js"
    if not apk_payload.is_file():
        sys.exit(f"missing prebuilt APK payload: {apk_payload}")

    payload_text = apk_payload.read_text()
    m = re.search(r"\((\d+)\s+bytes\s+uncompressed\)", payload_text)
    if not m:
        sys.exit("could not parse dex size from www/root_adb_payload_apk.js")
    dex_size = int(m.group(1))

    shutil.copyfile(apk_payload, variant / "root_adb_payload.js")
    for name in ("index.html", "v8prim.js", "root_adb.js", "root_ui.js"):
        shutil.copyfile(REPO / "www" / name, variant / name)

    rjs = variant / "root_adb.js"
    text = rjs.read_text()
    patched, n = re.subn(r"(ROOT_DEX_SIZE\s*=\s*)\d+", rf"\g<1>{dex_size}",
                         text, count=1)
    if n != 1:
        sys.exit("ROOT_DEX_SIZE not found in www/root_adb.js")
    rjs.write_text(patched)
    print(f"staged {variant} (ROOT_DEX_SIZE -> {dex_size})")
    return variant, dex_size


def find_port() -> str | None:
    import glob
    cands = [p for p in sorted(glob.glob("/dev/cu.*"))
             if "Bluetooth" not in p and "debug" not in p.lower()]
    if len(cands) == 1:
        return cands[0]
    if not cands:
        return None
    print("multiple serial ports found, pass --port explicitly:")
    for c in cands:
        print("  ", c)
    return None


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apk", action="store_true",
                    help="bundle the Vulcan launcher (verified download) and "
                         "build the with-apk DEX variant")
    ap.add_argument("--apk-path", default=None,
                    help="use this local APK instead of downloading (still "
                         "sha256-verified)")
    ap.add_argument("--port", default=None, help="serial port to flash")
    ap.add_argument("--no-flash", action="store_true", help="build only")
    ap.add_argument("--adbkey", default=None,
                    help="adb public key for the variant DEX payload "
                         "(default: build.py's ~/.android/adbkey.pub)")
    args = ap.parse_args()

    ensure_idf_env()

    # 1. Fresh TLS leaf.
    run([sys.executable, HERE / "make_certs.py"])

    # 2./3. Web content. With --apk, verify the APK up front so a bad
    # download fails before any build work.
    apk = None
    web_cmd = [sys.executable, HERE / "make_web_content.py"]
    if args.adbkey:
        web_cmd += ["--adbkey", args.adbkey]
    if args.apk or args.apk_path:
        apk = get_apk(args.apk_path)
        variant, _ = stage_apk_variant()
        run(web_cmd + ["--www", variant])
    else:
        run(web_cmd)

    # 4. Firmware build (set-target on first run).
    if not (PROJ / "sdkconfig").exists():
        run(["idf.py", "-C", PROJ, "set-target", "esp32s2"])
    run(["idf.py", "-C", PROJ, "build"])

    if args.no_flash:
        print("\nbuild complete (--no-flash). Flash with:")
        print(f"  python3 tools/build_and_flash.py --port <port>"
              + (" --apk" if args.apk else ""))
        return

    # 5. Flash firmware.
    port = args.port or find_port()
    if not port:
        sys.exit("no serial port found; connect the board or pass --port")
    run(["idf.py", "-C", PROJ, "-p", port, "flash"])

    # 6. Launcher APK into its own partition (already verified in step 2).
    if apk is not None:
        run([sys.executable, "-m", "esptool", "--chip", "esp32s2",
             "-p", port, "write_flash", APK_PARTITION_OFFSET, apk])

    print("\ndone. Join the 'PSPortalJailbreak' WiFi network from the Portal "
          "and run the jailbreak from its System Software Update screen.")


if __name__ == "__main__":
    main()