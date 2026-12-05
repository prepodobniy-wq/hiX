#!/usr/bin/env python3
"""Validate a HIXFS v3 image and report archives stored on it."""

import argparse
import json
import struct
from pathlib import Path

SECTOR = 512
META_SECTORS = 5
META_COPIES = (1, 7)
DATA_START = 19
MAX_FILES = 64
MAGIC = b"HIXFS01"
VERSION = 3
ARCHIVE_SUFFIXES = (".zip", ".tar", ".tgz", ".tar.gz", ".7z", ".rar", ".gz")


def fnv(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def read_meta(stream, sector):
    stream.seek(sector * SECTOR)
    blob = stream.read(META_SECTORS * SECTOR)
    if len(blob) != META_SECTORS * SECTOR:
        raise ValueError(f"metadata copy at sector {sector} is truncated")
    magic, version, generation, count, records_hash = struct.unpack_from(
        "<8sIIII", blob)
    if magic[:7] != MAGIC or version != VERSION:
        raise ValueError(f"invalid HIXFS metadata copy at sector {sector}")
    if count > MAX_FILES:
        raise ValueError(f"metadata copy at sector {sector} has too many files")
    records_size = count * 36
    records = blob[24:24 + records_size]
    if fnv(records) != records_hash:
        raise ValueError(f"metadata hash mismatch at sector {sector}")
    result = []
    for offset in range(0, records_size, 36):
        raw_name, start, size, data_hash = struct.unpack_from(
            "<24sIII", records, offset)
        name = raw_name.split(b"\0", 1)[0].decode("ascii")
        result.append({"name": name, "start": start, "size": size,
                       "data_hash": data_hash})
    return {"generation": generation, "files": result}


def check(path):
    with path.open("rb") as stream:
        size = path.stat().st_size
        sectors = size // SECTOR
        copies = [read_meta(stream, sector) for sector in META_COPIES]
        chosen = max(copies, key=lambda item: item["generation"])
        ranges = []
        for item in chosen["files"]:
            first = item["start"]
            last = first + (item["size"] + SECTOR - 1) // SECTOR
            if first < DATA_START or last > sectors:
                raise ValueError(f"{item['name']}: data is outside image")
            for other_first, other_last, other_name in ranges:
                if first < other_last and other_first < last:
                    raise ValueError(f"{item['name']}: overlaps {other_name}")
            stream.seek(first * SECTOR)
            data = stream.read(item["size"])
            if len(data) != item["size"] or fnv(data) != item["data_hash"]:
                raise ValueError(f"{item['name']}: payload hash mismatch")
            ranges.append((first, last, item["name"]))
        archives = [item["name"] for item in chosen["files"]
                    if item["name"].lower().endswith(ARCHIVE_SUFFIXES)]
        return {
            "image": str(path),
            "size": size,
            "generation": chosen["generation"],
            "files": [item["name"] for item in chosen["files"]],
            "archives": archives,
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if not args.image.is_file():
        parser.error(f"not a file: {args.image}")
    try:
        result = check(args.image)
    except (OSError, ValueError, UnicodeError) as exc:
        parser.error(str(exc))
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(f"hixfs-check: {len(result['files'])} file(s), "
              f"generation {result['generation']}")
        if result["archives"]:
            print("  archives: " + ", ".join(result["archives"]))
        else:
            print("  archives: none")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
