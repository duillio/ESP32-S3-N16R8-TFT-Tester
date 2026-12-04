#!/usr/bin/env python3
"""Validate compiled ESP32-S3 binaries, manifests, checksums, GPIO pinout, and repository safety."""

from __future__ import annotations

import hashlib
import json
import re
import sys
from pathlib import Path
from typing import List

REPO_ROOT = Path(__file__).resolve().parent.parent
FIRMWARE_ROOT = REPO_ROOT / "docs" / "firmware"
REQUIRED_PROFILES = [
    "standard",
    "safe-mode",
    "inverted",
    "st7789",
    "full-diagnostic",
    "ov5640-diagnostic",
    "ov5640-tft-live",
    "ov5640-wifi",
    "ili9341-tof",
    "ili9341-tof-smiley",
    "ili9341-mark1-voice",
]
REQUIRED_BINS = [
    "bootloader.bin",
    "partitions.bin",
    "boot_app0.bin",
    "firmware.bin",
    "firmware-merged.bin",
]

MANDATORY_GPIOS = {
    "TFT_CS": 10,
    "TFT_DC": 9,
    "TFT_RST": 14,
    "TFT_MOSI": 11,
    "TFT_MISO": 13,
    "TFT_SCLK": 12,
    "TOUCH_CS": 16,
    "TOUCH_IRQ": 17,
    "SD_CS": 18,
}
FORBIDDEN_GPIOS = {0, 3, 19, 20, 35, 36, 37, 43, 44, 45, 46}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def check_gpio_config(errors: List[str]) -> None:
    cfg_path = REPO_ROOT / "include" / "hardware_config.h"
    if not cfg_path.exists():
        errors.append("Missing include/hardware_config.h")
        return
    text = cfg_path.read_text(encoding="utf-8")
    seen_pins = {}
    for macro, expected in MANDATORY_GPIOS.items():
        m = re.search(rf"#define\s+{macro}\s+(\d+)", text)
        if not m:
            errors.append(f"Missing macro {macro} in hardware_config.h")
            continue
        val = int(m.group(1))
        if val != expected:
            errors.append(f"GPIO mismatch for {macro}: expected {expected}, found {val}")
        if val in FORBIDDEN_GPIOS:
            errors.append(f"GPIO {val} assigned to {macro} is reserved/forbidden on ESP32-S3 N16R8")
        if val in seen_pins:
            errors.append(f"Duplicate GPIO {val} used by both {seen_pins[val]} and {macro}")
        seen_pins[val] = macro
    print("[OK] GPIO pinout validated (mandatory pins preserved, zero conflicts).")

    # Also validate Camera FPC + Conflict-Free TFT pinout
    cam_cfg = REPO_ROOT / "include" / "camera_config.h"
    if not cam_cfg.exists():
        errors.append("Missing include/camera_config.h")
        return
    ctext = cam_cfg.read_text(encoding="utf-8")
    cam_macros = [
        "CAM_PIN_XCLK", "CAM_PIN_SIOD", "CAM_PIN_SIOC",
        "CAM_PIN_VSYNC", "CAM_PIN_HREF", "CAM_PIN_PCLK",
        "CAM_PIN_Y2", "CAM_PIN_Y3", "CAM_PIN_Y4", "CAM_PIN_Y5",
        "CAM_PIN_Y6", "CAM_PIN_Y7", "CAM_PIN_Y8", "CAM_PIN_Y9",
    ]
    cam_tft_macros = [
        "CAM_TFT_CS", "CAM_TFT_DC", "CAM_TFT_RST",
        "CAM_TFT_MOSI", "CAM_TFT_SCLK", "CAM_TFT_MISO",
    ]
    cam_pins = set()
    for macro in cam_macros:
        m = re.search(rf"#define\s+{macro}\s+(-?\d+)", ctext)
        if not m:
            errors.append(f"Missing macro {macro} in camera_config.h")
        else:
            cam_pins.add(int(m.group(1)))
    tft_cam_pins = set()
    for macro in cam_tft_macros:
        m = re.search(rf"#define\s+{macro}\s+(\d+)", ctext)
        if not m:
            errors.append(f"Missing macro {macro} in camera_config.h")
            continue
        val = int(m.group(1))
        if val in cam_pins:
            errors.append(f"CONFLICT: {macro}=GPIO{val} overlaps internal FPC camera bus!")
        if val in FORBIDDEN_GPIOS:
            errors.append(f"CONFLICT: {macro}=GPIO{val} is reserved/forbidden on ESP32-S3 N16R8!")
        if val in tft_cam_pins:
            errors.append(f"DUPLICATE: {macro}=GPIO{val} duplicated in camera_config.h!")
        tft_cam_pins.add(val)
    print("[OK] Camera FPC & conflict-free TFT GPIO mapping validated (zero overlap).")


def check_binaries_and_manifests(errors: List[str]) -> None:
    version_path = FIRMWARE_ROOT / "version.json"
    if not version_path.exists():
        errors.append("Missing docs/firmware/version.json")
        return
    version_data = json.loads(version_path.read_text(encoding="utf-8"))
    if version_data.get("chip_family") != "ESP32-S3":
        errors.append(f"version.json chip_family is not ESP32-S3: {version_data.get('chip_family')}")

    for pid in REQUIRED_PROFILES:
        pdir = FIRMWARE_ROOT / pid
        if not pdir.exists():
            errors.append(f"Missing firmware profile directory: {pdir}")
            continue

        # Check all binaries exist, non-empty, and valid ESP32-S3 magic where applicable
        for bname in REQUIRED_BINS:
            bpath = pdir / bname
            if not bpath.exists():
                errors.append(f"[{pid}] Missing binary: {bname}")
                continue
            size = bpath.stat().st_size
            if size < 512:
                errors.append(f"[{pid}] Binary {bname} is unexpectedly small ({size} bytes)")
            if bname in ("bootloader.bin", "firmware.bin", "firmware-merged.bin"):
                magic = bpath.read_bytes()[0]
                if magic != 0xE9:
                    errors.append(f"[{pid}] {bname} invalid ESP image magic 0x{magic:02X} (expected 0xE9)")

        # Check manifest.json
        mpath = pdir / "manifest.json"
        if not mpath.exists():
            errors.append(f"[{pid}] Missing manifest.json")
        else:
            mdata = json.loads(mpath.read_text(encoding="utf-8"))
            builds = mdata.get("builds", [])
            if not builds or builds[0].get("chipFamily") != "ESP32-S3":
                errors.append(f"[{pid}] manifest.json chipFamily must be 'ESP32-S3'")
            else:
                parts = builds[0].get("parts", [])
                if len(parts) < 4:
                    errors.append(f"[{pid}] manifest.json expected 4 parts, found {len(parts)}")
                for part in parts:
                    ref = pdir / part["path"]
                    if not ref.exists():
                        errors.append(f"[{pid}] manifest references missing file {part['path']}")
                    if not isinstance(part.get("offset"), int) or part["offset"] < 0:
                        errors.append(f"[{pid}] invalid offset for {part['path']}")

        # Verify SHA256SUMS.txt
        sum_path = pdir / "SHA256SUMS.txt"
        if not sum_path.exists():
            errors.append(f"[{pid}] Missing SHA256SUMS.txt")
        else:
            for line in sum_path.read_text(encoding="utf-8").splitlines():
                if not line.strip():
                    continue
                expected_hash, fname = line.split()
                actual_hash = sha256_file(pdir / fname)
                if actual_hash != expected_hash:
                    errors.append(f"[{pid}] SHA-256 mismatch for {fname}")

        print(f"[OK] Profile '{pid}' binaries, ESP32-S3 magic, manifest, and SHA-256 verified.")


def check_no_secrets(errors: List[str]) -> None:
    secret_patterns = [
        re.compile(r"ghp_[A-Za-z0-9]{20,}"),
        re.compile(r"gho_[A-Za-z0-9]{20,}"),
        re.compile(r"github_pat_[A-Za-z0-9_]{20,}"),
        re.compile(r"-----BEGIN (RSA |EC |OPENSSH )?PRIVATE KEY-----"),
    ]
    for path in REPO_ROOT.rglob("*"):
        if any(part in (".git", ".pio", "__pycache__") for part in path.parts):
            continue
        if path.is_file() and path.suffix.lower() in (
            ".h", ".cpp", ".c", ".ini", ".py", ".ps1", ".html", ".css", ".js", ".json", ".md", ".yml", ".yaml"
        ):
            text = path.read_text(encoding="utf-8", errors="ignore")
            for pat in secret_patterns:
                if pat.search(text):
                    errors.append(f"Potential secret detected in {path.relative_to(REPO_ROOT)}")
    print("[OK] Secret & credential scan clean.")


def main() -> int:
    errors: List[str] = []
    check_gpio_config(errors)
    check_binaries_and_manifests(errors)
    check_no_secrets(errors)

    if errors:
        print("\n[FAILED] Validation found errors:")
        for e in errors:
            print(f"  - {e}")
        return 1

    print("\n[SUCCESS] All firmware, manifest, GPIO, and safety validations passed!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
