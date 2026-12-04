#!/usr/bin/env python3
"""Generate ESP Web Tools manifest.json, SHA256SUMS.txt, and version.json."""

from __future__ import annotations

import argparse
import hashlib
import json
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List

PROFILES: Dict[str, Dict[str, str]] = {
    "standard": {
        "name": "ESP32-S3 TFT Diagnostic — ILI9341 Standard (10 MHz)",
        "short_name": "ILI9341 Standard",
        "driver": "ILI9341",
        "spi_mhz": "10",
    },
    "safe-mode": {
        "name": "ESP32-S3 TFT Diagnostic — ILI9341 Safe Mode (1 MHz)",
        "short_name": "ILI9341 Safe Mode",
        "driver": "ILI9341",
        "spi_mhz": "1",
    },
    "inverted": {
        "name": "ESP32-S3 TFT Diagnostic — ILI9341 Inverted Colors",
        "short_name": "ILI9341 Inverted Colors",
        "driver": "ILI9341",
        "spi_mhz": "10",
    },
    "st7789": {
        "name": "ESP32-S3 TFT Diagnostic — ST7789 Experimental",
        "short_name": "ST7789 Experimental",
        "driver": "ST7789",
        "spi_mhz": "10",
    },
    "full-diagnostic": {
        "name": "ESP32-S3 TFT Diagnostic — Full Diagnostic (TFT + Touch + microSD)",
        "short_name": "Full Diagnostic",
        "driver": "ILI9341",
        "spi_mhz": "10",
    },
    "ov5640-diagnostic": {
        "name": "ESP32-S3 Camera — OV5640 Camera Diagnostic (FPC Only)",
        "short_name": "OV5640 Camera Diagnostic",
        "driver": "OV5640 (SCCB/DVP)",
        "spi_mhz": "N/A (No TFT)",
    },
    "ov5640-tft-live": {
        "name": "ESP32-S3 Camera — OV5640 TFT Live View (Conflict-Free GPIOs)",
        "short_name": "OV5640 TFT Live View",
        "driver": "OV5640 + ILI9341",
        "spi_mhz": "40",
    },
    "ov5640-wifi": {
        "name": "ESP32-S3 Camera — OV5640 Wi-Fi MJPEG Stream Server",
        "short_name": "OV5640 Wi-Fi Camera",
        "driver": "OV5640 + Wi-Fi AP/STA",
        "spi_mhz": "N/A (No TFT)",
    },
    "ili9341-tof": {
        "name": "ESP32-S3 ToF — ILI9341 Standard + VL53L0X/VL53L1X Auto-Detect",
        "short_name": "ILI9341 + VL53L0X/VL53L1X",
        "driver": "ILI9341 + VL53L0X/VL53L1X",
        "spi_mhz": "10",
    },
    "ili9341-tof-smiley": {
        "name": "ESP32-S3 Smiley — ILI9341 + VL53L0X/VL53L1X Robot Face",
        "short_name": "ILI9341 + VL53L0X/VL53L1X + Smiley",
        "driver": "ILI9341 + VL53L0X/VL53L1X",
        "spi_mhz": "10",
    },
    "ili9341-mark1-voice": {
        "name": "Project Mark I — ILI9341 + ToF + Smiley + MAX98357A Voice + Wi-Fi",
        "short_name": "ILI9341 + ToF + Smiley + Voz (Mark I)",
        "driver": "ILI9341 + VL53L0X/VL53L1X + MAX98357A I2S",
        "spi_mhz": "10",
    },
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def generate_profile_manifest(
    profile_dir: Path,
    profile_id: str,
    version: str,
    offsets: Dict[str, int],
) -> Dict:
    meta = PROFILES[profile_id]
    parts: List[Dict] = []

    ordered_files = [
        "bootloader.bin",
        "partitions.bin",
        "boot_app0.bin",
        "firmware.bin",
    ]
    for fname in ordered_files:
        fpath = profile_dir / fname
        if not fpath.exists():
            raise FileNotFoundError(f"Missing required binary: {fpath}")
        if fname not in offsets:
            raise KeyError(f"Missing verified flash offset for {fname}")
        parts.append({"path": fname, "offset": offsets[fname]})

    manifest = {
        "name": meta["name"],
        "version": version,
        "home_assistant_domain": "esphome",
        "new_install_prompt_erase": False,
        "builds": [
            {
                "chipFamily": "ESP32-S3",
                "parts": parts,
            }
        ],
    }

    manifest_path = profile_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    # Write SHA256SUMS.txt
    checksum_lines: List[str] = []
    file_hashes: Dict[str, Dict] = {}
    for fname in ordered_files + ["firmware-merged.bin"]:
        fpath = profile_dir / fname
        if fpath.exists():
            digest = sha256_file(fpath)
            checksum_lines.append(f"{digest}  {fname}")
            file_hashes[fname] = {
                "size_bytes": fpath.stat().st_size,
                "sha256": digest,
            }

    (profile_dir / "SHA256SUMS.txt").write_text(
        "\n".join(checksum_lines) + "\n", encoding="utf-8"
    )

    return {
        "id": profile_id,
        "name": meta["short_name"],
        "driver": meta["driver"],
        "spi_mhz": meta["spi_mhz"],
        "manifest": f"{profile_id}/manifest.json",
        "merged_bin": f"{profile_id}/firmware-merged.bin",
        "merged_size_bytes": file_hashes.get("firmware-merged.bin", {}).get("size_bytes", 0),
        "merged_sha256": file_hashes.get("firmware-merged.bin", {}).get("sha256", ""),
        "firmware_size_bytes": file_hashes.get("firmware.bin", {}).get("size_bytes", 0),
        "firmware_sha256": file_hashes.get("firmware.bin", {}).get("sha256", ""),
        "offsets": {k: hex(v) for k, v in offsets.items()},
        "files": file_hashes,
    }


def write_version_index(firmware_root: Path, version: str, profile_summaries: Dict[str, Dict]) -> None:
    version_doc = {
        "project": "ESP32-S3-N16R8-TFT-Tester",
        "version": version,
        "chip_family": "ESP32-S3",
        "flash_size": "16MB",
        "psram": "8MB OPI",
        "generated_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "profiles": profile_summaries,
    }
    out_path = firmware_root / "version.json"
    out_path.write_text(json.dumps(version_doc, indent=2) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate WebFlash manifests and checksums")
    parser.add_argument("--firmware-root", default="docs/firmware", help="Root firmware directory")
    parser.add_argument("--version", default="1.0.0", help="Semantic firmware version")
    parser.add_argument("--bootloader-offset", default="0x0")
    parser.add_argument("--partitions-offset", default="0x8000")
    parser.add_argument("--boot-app0-offset", default="0xe000")
    parser.add_argument("--firmware-offset", default="0x10000")
    args = parser.parse_args()

    offsets = {
        "bootloader.bin": int(args.bootloader_offset, 0),
        "partitions.bin": int(args.partitions_offset, 0),
        "boot_app0.bin": int(args.boot_app0_offset, 0),
        "firmware.bin": int(args.firmware_offset, 0),
    }

    root = Path(args.firmware_root)
    summaries: Dict[str, Dict] = {}
    for pid in PROFILES:
        pdir = root / pid
        if pdir.exists():
            summaries[pid] = generate_profile_manifest(pdir, pid, args.version, offsets)

    write_version_index(root, args.version, summaries)
    print(f"[OK] Generated manifests and version.json for {len(summaries)} profiles.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
