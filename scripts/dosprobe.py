#!/usr/bin/env python3
"""Inspect a DOS COM or MZ executable without executing it."""

import argparse
import json
import struct
import sys
from pathlib import Path


def u16(data, off):
    return struct.unpack_from("<H", data, off)[0]


def scan_calls(data):
    interrupts = {}
    dos_functions = {}
    video_modes = {}

    for i, byte in enumerate(data):
        if byte != 0xCD or i + 1 >= len(data):
            continue
        vector = data[i + 1]
        key = f"{vector:02x}"
        interrupts[key] = interrupts.get(key, 0) + 1
        if vector == 0x21:
            ah = data[i - 1] if i >= 2 and data[i - 2] == 0xB4 else None
            if ah is not None:
                dos_functions[f"{ah:02x}"] = dos_functions.get(f"{ah:02x}", 0) + 1
        if vector == 0x10 and i >= 3 and data[i - 3] == 0xB8:
            mode = u16(data, i - 2)
            if mode in (0x0003, 0x0013):
                video_modes[f"{mode:04x}"] = video_modes.get(f"{mode:04x}", 0) + 1

    return interrupts, dos_functions, video_modes


def probe(path):
    data = path.read_bytes()
    result = {
        "file": str(path),
        "size": len(data),
        "format": "unknown",
        "entry": None,
        "image_size": None,
        "requires_real_mode": False,
        "signals": [],
    }

    image = data
    if len(data) >= 28 and data[:2] == b"MZ":
        pages = u16(data, 4)
        last_page = u16(data, 2)
        result["format"] = "MZ"
        result["requires_real_mode"] = True
        result["header_paragraphs"] = u16(data, 8)
        result["relocations"] = u16(data, 6)
        result["initial_cs_ip"] = [u16(data, 0x16), u16(data, 0x14)]
        result["initial_ss_sp"] = [u16(data, 0x0E), u16(data, 0x10)]
        result["overlay"] = u16(data, 0x1A)
        result["entry"] = f"{u16(data, 0x16):04x}:{u16(data, 0x14):04x}"
        image_size = pages * 512
        if last_page:
            image_size -= 512 - last_page
        result["image_size"] = image_size
        image = data[u16(data, 8) * 16 : image_size]
        if result["relocations"]:
            result["signals"].append("relocation-table")
    elif len(data) <= 0xFF00:
        result["format"] = "COM"
        result["entry"] = "0000:0100"
        result["image_size"] = len(data)
        result["requires_real_mode"] = True
        image = data
    else:
        result["signals"].append("not-a-small-COM-or-MZ-image")
        return result

    interrupts, dos_functions, video_modes = scan_calls(image)
    result["interrupts"] = interrupts
    result["dos_functions_ah"] = dos_functions
    result["video_modes"] = video_modes
    if "16" in interrupts:
        result["signals"].append("BIOS-keyboard-int-16h")
    if "10" in interrupts:
        result["signals"].append("BIOS-video-int-10h")
    if "21" in interrupts:
        result["signals"].append("DOS-services-int-21h")
    if "33" in interrupts:
        result["signals"].append("mouse-int-33h")
    if "0013" in video_modes:
        result["signals"].append("VGA-mode-13h")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="DOS .COM or .EXE image")
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    args = parser.parse_args()

    if not args.image.is_file():
        parser.error(f"not a file: {args.image}")
    result = probe(args.image)
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(f"{result['file']}: {result['format']} ({result['size']} bytes)")
        print(f"  entry: {result['entry']}")
        if result["image_size"] is not None:
            print(f"  image: {result['image_size']} bytes")
        if result.get("relocations"):
            print(f"  relocations: {result['relocations']}")
        if result["interrupts"]:
            print("  interrupts: " + ", ".join(
                f"int {k}h x{v}" for k, v in sorted(
                    result["interrupts"].items(), key=lambda item: int(item[0], 16))
            ))
        if result["signals"]:
            print("  signals: " + ", ".join(result["signals"]))
        if result["format"] == "unknown":
            print("  status: no supported DOS image detected")
    return 0


if __name__ == "__main__":
    sys.exit(main())
