#!/usr/bin/env python3
"""Extract a user-supplied DOS game archive for a bounded HIXFS image."""

import argparse
import re
import shutil
import subprocess
import tarfile
import tempfile
import zipfile
from pathlib import Path

MAX_FILES = 64
MAX_SIZE = 256 * 1024
NAME_RE = re.compile(r"^[A-Za-z0-9._#-]{1,23}$")
EXTENSIONS = {".com", ".exe", ".dn1", ".dn2", ".dn3", ".dat", ".lev", ".epi"}


def members(archive):
    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as source:
            items = [item for item in source.infolist() if not item.is_dir()]
            if all(item.compress_type in (zipfile.ZIP_STORED,
                                          zipfile.ZIP_DEFLATED)
                   for item in items):
                for item in items:
                    yield item.filename, item.file_size, source.open(item)
                return
            for item in items:
                path = Path(item.filename)
                if path.is_absolute() or ".." in path.parts:
                    raise ValueError(f"unsafe archive path: {item.filename}")
            with tempfile.TemporaryDirectory() as stage:
                try:
                    subprocess.run(
                        ["unzip", "-oq", str(archive), "-d", stage],
                        check=True, stdout=subprocess.DEVNULL,
                        stderr=subprocess.PIPE, text=True)
                except (OSError, subprocess.CalledProcessError) as exc:
                    raise ValueError("archive uses unsupported ZIP compression") from exc
                for item in items:
                    extracted = Path(stage) / item.filename
                    yield item.filename, extracted.stat().st_size, extracted.open("rb")
        return
    if tarfile.is_tarfile(archive):
        with tarfile.open(archive) as source:
            for item in source.getmembers():
                if not item.isfile():
                    continue
                stream = source.extractfile(item)
                if stream is not None:
                    yield item.name, item.size, stream
        return
    raise ValueError("archive must be ZIP or tar")


def basename(name):
    path = Path(name)
    if path.is_absolute() or ".." in path.parts:
        raise ValueError(f"unsafe archive path: {name}")
    result = path.name
    if not result or Path(result).suffix.lower() not in EXTENSIONS:
        return None
    if not NAME_RE.fullmatch(result):
        raise ValueError(f"unsupported DOS filename: {result}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--stage", type=Path, required=True)
    args = parser.parse_args()
    if not args.archive.is_file():
        parser.error(f"not a file: {args.archive}")

    args.stage.mkdir(parents=True, exist_ok=True)
    seen = set()
    selected = 0
    try:
        for original, size, stream in members(args.archive):
            name = basename(original)
            if name is None:
                stream.close()
                continue
            key = name.lower()
            if key in seen:
                raise ValueError(f"duplicate archive basename: {name}")
            if size > MAX_SIZE:
                raise ValueError(f"{name} exceeds HIXFS 256 KiB file limit")
            if selected >= MAX_FILES:
                raise ValueError("archive contains more than 64 game files")
            seen.add(key)
            target = args.stage / name
            with target.open("wb") as output:
                shutil.copyfileobj(stream, output)
            stream.close()
            selected += 1
            print(target)
    except (OSError, ValueError, tarfile.TarError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    if not any(name.upper().endswith((".EXE", ".COM")) for name in seen):
        parser.error("archive has no DOS executable")
    if not any(name.upper().endswith((".DN1", ".DN2", ".DN3")) for name in seen):
        parser.error("archive has no Duke episode data (*.DN1/*.DN2/*.DN3)")


if __name__ == "__main__":
    main()
