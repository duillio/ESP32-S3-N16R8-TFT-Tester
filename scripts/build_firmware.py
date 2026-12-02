#!/usr/bin/env python3
"""Compile all ESP32-S3 diagnostic firmware profiles, extract real flash offsets,
build merged binaries, and generate WebFlash manifests & SHA-256 checksums.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Tuple

from generate_manifest import PROFILES, generate_profile_manifest, write_version_index

REPO_ROOT = Path(__file__).resolve().parent.parent
FIRMWARE_OUT_ROOT = REPO_ROOT / "docs" / "firmware"


def find_pio() -> str:
    pio = shutil.which("pio")
    if pio:
        return pio
    candidate = Path.home() / ".platformio" / "penv" / "Scripts" / "pio.exe"
    if candidate.exists():
        return str(candidate)
    candidate_unix = Path.home() / ".platformio" / "penv" / "bin" / "pio"
    if candidate_unix.exists():
        return str(candidate_unix)
    raise FileNotFoundError("PlatformIO CLI ('pio') not found.")


def find_esptool() -> List[str]:
    pio_esptool = Path.home() / ".platformio" / "packages" / "tool-esptool" / "esptool.py"
    if pio_esptool.exists():
        return [sys.executable, str(pio_esptool)]
    esptool_exe = shutil.which("esptool") or shutil.which("esptool.py")
    if esptool_exe:
        return [esptool_exe]
    return [sys.executable, "-m", "esptool"]


def read_firmware_version() -> str:
    cfg = REPO_ROOT / "include" / "firmware_config.h"
    text = cfg.read_text(encoding="utf-8")
    m = re.search(r'#define\s+FIRMWARE_VERSION\s+"([^"]+)"', text)
    return m.group(1) if m else "1.0.0"


def get_real_flash_layout(pio: str, env_name: str) -> Tuple[Dict[str, Tuple[int, Path]], str, str]:
    """Query PlatformIO idedata for exact ESP32-S3 flash images and offsets."""
    proc = subprocess.run(
        [pio, "run", "-e", env_name, "-t", "idedata"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        check=True,
    )
    out = proc.stdout
    start = out.find("{")
    if start < 0:
        raise RuntimeError(f"Could not locate JSON in pio idedata output for {env_name}")
    data, _ = json.JSONDecoder().raw_decode(out[start:])
    extra = data.get("extra", {})
    flash_images = extra.get("flash_images", [])
    app_offset = int(extra.get("application_offset", "0x10000"), 0)

    layout: Dict[str, Tuple[int, Path]] = {}
    for item in flash_images:
        src_path = Path(item["path"])
        offset = int(item["offset"], 0)
        layout[src_path.name] = (offset, src_path)

    fw_bin = REPO_ROOT / ".pio" / "build" / env_name / "firmware.bin"
    layout["firmware.bin"] = (app_offset, fw_bin)

    # Verify required parts exist
    for req in ("bootloader.bin", "partitions.bin", "boot_app0.bin", "firmware.bin"):
        if req not in layout:
            raise RuntimeError(f"PlatformIO idedata for '{env_name}' did not report '{req}'")
        if not layout[req][1].exists():
            raise FileNotFoundError(f"Expected build artifact missing: {layout[req][1]}")

    return layout, "dio", "80m"


def build_and_package_profile(pio: str, esptool_cmd: List[str], env_name: str, version: str) -> Dict:
    print(f"\n=== Building profile: {env_name} ===")
    subprocess.run([pio, "run", "-e", env_name], cwd=REPO_ROOT, check=True)

    layout, flash_mode, flash_freq = get_real_flash_layout(pio, env_name)
    out_dir = FIRMWARE_OUT_ROOT / env_name
    out_dir.mkdir(parents=True, exist_ok=True)

    offsets: Dict[str, int] = {}
    merge_args: List[str] = []

    for fname in ("bootloader.bin", "partitions.bin", "boot_app0.bin", "firmware.bin"):
        offset, src_path = layout[fname]
        dst_path = out_dir / fname
        shutil.copy2(src_path, dst_path)
        offsets[fname] = offset
        merge_args.extend([hex(offset), str(dst_path)])
        print(f"  [BIN] {fname:16s} @ {hex(offset):8s} ({dst_path.stat().st_size} bytes)")

    merged_path = out_dir / "firmware-merged.bin"
    cmd = esptool_cmd + [
        "--chip", "esp32s3",
        "merge-bin",
        "-o", str(merged_path),
        "--flash-mode", flash_mode,
        "--flash-freq", flash_freq,
        "--flash-size", "16MB",
    ] + merge_args

    print(f"  [MERGE] Creating {merged_path.name}...")
    subprocess.run(cmd, cwd=REPO_ROOT, check=True)
    print(f"  [OK] {merged_path.name} ({merged_path.stat().st_size} bytes)")

    return generate_profile_manifest(out_dir, env_name, version, offsets)


def main() -> int:
    parser = argparse.ArgumentParser(description="Build all ESP32-S3 TFT Diagnostic firmware profiles")
    parser.add_argument(
        "--envs",
        nargs="+",
        default=list(PROFILES.keys()),
        choices=list(PROFILES.keys()),
        help="Profiles to build (default: all 5)",
    )
    args = parser.parse_args()

    pio = find_pio()
    esptool_cmd = find_esptool()
    version = read_firmware_version()

    print(f"Project version : {version}")
    print(f"PlatformIO      : {pio}")
    print(f"esptool         : {' '.join(esptool_cmd)}")
    print(f"Profiles        : {', '.join(args.envs)}")

    summaries: Dict[str, Dict] = {}
    version_path = FIRMWARE_OUT_ROOT / "version.json"
    if version_path.exists():
        try:
            existing = json.loads(version_path.read_text(encoding="utf-8"))
            summaries.update(existing.get("profiles", {}))
        except Exception:
            pass

    for env_name in args.envs:
        summaries[env_name] = build_and_package_profile(pio, esptool_cmd, env_name, version)

    write_version_index(FIRMWARE_OUT_ROOT, version, summaries)
    print(f"\n[SUCCESS] Built and packaged {len(summaries)} profile(s) into {FIRMWARE_OUT_ROOT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
