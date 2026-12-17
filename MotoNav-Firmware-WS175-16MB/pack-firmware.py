"""Assemble first-install (no-eFuse) and phone OTA images for MotoNav WS175 Pro."""

import argparse
from datetime import datetime
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory


PROJECT = Path(__file__).resolve().parent
APP_OFFSET = 0x10000
APP_MAX_BYTES = 0x600000
BOARD_MARKER = b"MNBOARD:WS175:OTA1"


def package(build: Path) -> Path:
    flash_args = json.loads((build / "flasher_args.json").read_text(encoding="utf-8"))
    if flash_args["extra_esptool_args"]["chip"] != "esp32s3":
        raise ValueError("Expected an ESP32-S3 build.")

    segments = {
        int(address, 16): build / filename
        for address, filename in flash_args["flash_files"].items()
    }
    if segments.keys() != {0x0, 0x8000, 0xE000, APP_OFFSET}:
        raise ValueError(f"Unexpected flash layout: {[hex(k) for k in sorted(segments)]}")

    app = segments[APP_OFFSET].read_bytes()
    app_hash = sha256(app)
    if not app.startswith(b"\xe9") or BOARD_MARKER not in app or len(app) > APP_MAX_BYTES:
        raise ValueError("Expected a MotoNav WS175 app that fits the OTA partition.")

    output = PROJECT / "dist" / "ws175-pro"
    output.parent.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=output.parent) as staging:
        staging = Path(staging)
        stamp = datetime.now().strftime("%Y%m%d-%H%M")
        first_install = staging / f"MotoNav-WS175-16MB-{stamp}-full-0x0.bin"
        ota = staging / f"MotoNav-WS175-16MB-{stamp}.mnav"
        merge_args = [
            argument
            for offset, path in sorted(segments.items())
            for argument in (hex(offset), str(path))
        ]
        subprocess.run(
            [sys.executable, "-m", "esptool", "--chip", "esp32s3", "merge_bin",
             "--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", "16MB",
             "--output", str(first_install), *merge_args],
            check=True,
        )
        merged = first_install.read_bytes()
        for offset, path in segments.items():
            segment = path.read_bytes()
            if merged[offset:offset + len(segment)] != segment:
                raise ValueError(f"Merged image differs at {offset:#x}.")
        ota.write_bytes(b"MN175OTA" + struct.pack("<I", len(app)) + app_hash.digest() + app)
        checksums = staging / "SHA256SUMS.txt"
        checksums.write_text(
            "".join(f"{sha256(path.read_bytes()).hexdigest()}  {path.name}\n"
                    for path in (first_install, ota)),
            encoding="utf-8",
        )
        output.mkdir(exist_ok=True)
        for path in (first_install, ota, checksums):
            path.replace(output / path.name)
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=PROJECT / "build")
    args = parser.parse_args()
    try:
        print(package(args.build_dir.resolve()))
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Packaging failed: {error}\n")


if __name__ == "__main__":
    main()
