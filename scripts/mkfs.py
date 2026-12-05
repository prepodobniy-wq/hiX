#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build a small hix persistent game image.

Example:
    scripts/mkfs.py /tmp/hix.img --size-mib 16 \
        --add build/user/apps/hello3.elf:hello3
"""
import argparse
import os
import struct

SECTOR = 512
META_SECTORS = 5
DATA_START = 19
MAX_FILES = 64
META_A = 1
META_B = 7
NAME_MAX = 23
MAGIC = b"HIXFS01"
VERSION = 3


def fnv(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("image")
    parser.add_argument("--size-mib", type=int, default=16)
    parser.add_argument("--add", action="append", default=[], metavar="FILE:NAME")
    args = parser.parse_args()
    if len(args.add) > MAX_FILES:
        parser.error("too many files")

    files = []
    for item in args.add:
        source, sep, name = item.rpartition(":")
        if not sep or not source or not name or len(name) > NAME_MAX:
            parser.error("bad --add FILE:NAME")
        if "/" in name:
            parser.error("NAME must not contain '/'")
        with open(source, "rb") as stream:
            data = stream.read()
        files.append((name, data))

    records = []
    sector = DATA_START
    payload = bytearray()
    for name, data in files:
        records.append((name.encode() + b"\0", sector, len(data), fnv(data)))
        payload += data
        sector += (len(data) + SECTOR - 1) // SECTOR

    record_blob = b"".join(
        struct.pack("<24sIII", name.ljust(24, b"\0"), start, size, digest)
        for name, start, size, digest in records
    )
    meta = struct.pack("<8sIIII", MAGIC.ljust(8, b"\0"), VERSION, 1,
                       len(records), fnv(record_blob))
    meta = (meta + record_blob).ljust(META_SECTORS * SECTOR, b"\0")
    image_size = max(args.size_mib * 1024 * 1024, sector * SECTOR)
    with open(args.image, "wb") as stream:
        stream.truncate(image_size)
        for base in (META_A, META_B):
            stream.seek(base * SECTOR)
            stream.write(meta)
        stream.seek(DATA_START * SECTOR)
        for _, data in files:
            stream.write(data)
            stream.write(b"\0" * ((-len(data)) % SECTOR))
    print("hixfs: %d file(s), %d MiB -> %s" %
          (len(files), image_size // (1024 * 1024), args.image))


if __name__ == "__main__":
    main()
