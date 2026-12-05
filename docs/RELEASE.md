# How a release is prepared

An hix release is one tag `vX.Y.Z` and one set of files. The version is stored
only in `include/hix/version.h`; neither the README, nor the tests, nor the
Makefile contain a separate copy of the number.

## What `make release` does

`scripts/release.sh` intentionally does not touch git and does not publish
anything. It builds and verifies exactly what will go into the tag:

1. `make clean` — a clean build.
2. `make STRICT=1 all` — strict C/NASM build with `-Werror`, including the ISO
   when GRUB is available.
3. `make verify` — style, Multiboot and host tests.
4. `python3 scripts/smoke.py` — boot in QEMU and exercise COM1:
   `dmesg`, splash, `uname`, `crypto`, `progs`, `kitinfo`, `lsbin`, `fstest`,
   `cryptotest`, `hixfetch`, the screensaver, the demo script and `halt`.
5. Packaging.

The verification does not "trust" the previous build: `make verify` reruns the
host tests and compares frames, and the smoke test boots exactly
`build/hix.elf`.

## Result

    dist/
      SHA256SUMS
      hix-1.0.3-src.tar.gz
      hix-1.0.3/
        SHA256SUMS
        hix.elf
        hix.iso
        README.md
        LICENSE
        BUILD-INFO
        build.log
        verify.log
        smoke.log
        smoke/serial.log
        smoke/shots/
        docs/
        config/hix.conf
        grub.cfg

`dist/SHA256SUMS` — checksums of the three published files (`hix.elf`,
`hix.iso`, `hix-1.0.3-src.tar.gz`) under the names they will have on the
release page: download them into one directory and check with
`sha256sum -c SHA256SUMS`. Inside `hix-1.0.3/SHA256SUMS` are the checksums of
the whole directory with documentation, logs and frames; check it from the
root of the unpacked package.

`BUILD-INFO` contains the version, date, git commit (for a checkout), compiler
versions and kernel size. Logs are attached so the verification is
reproducible.

## Before running

    scripts/hixctl doctor    # gcc -m32, nasm, grub and qemu
    make release

The script fails if GRUB or QEMU is missing: a release must not silently end up
without an ISO or a boot check.
`DIST=/path` changes the output directory.

## Tag and publication

When `dist/` is verified, create the repository and tag (if they do not exist
yet):

    git init
    git add .
    git commit -m "hix 1.0.3"
    git tag -a v1.0.3 -m "hix 1.0.3"
    git remote add origin git@github.com:OWNER/hix.git
    git push -u origin main
    git push origin v1.0.3

Then publish the files:

    gh release create v1.0.3 \
        dist/hix-1.0.3/hix.elf \
        dist/hix-1.0.3/hix.iso \
        dist/hix-1.0.3-src.tar.gz \
        dist/SHA256SUMS \
        --title "hix 1.0.3" \
        --notes-file docs/CHANGELOG.md

If GitHub CLI is not configured, attach the same four files manually on the
Releases page. `dist/hix-1.0.3/` (documentation and logs) can be attached in
full or left in CI artifacts — the ELF, ISO, sources and checksums are what
matter to the user.

## After publication

1. Download `hix.elf`, `hix.iso`, the sources and `SHA256SUMS` into a clean
   directory and verify: `sha256sum -c SHA256SUMS`.
2. Boot the ISO in QEMU: `qemu-system-i386 -m 128M -cdrom hix-1.0.3.iso`.
3. Check `hix.elf` with `-kernel` and `make smoke` from the source archive.
4. Make sure `BUILD-INFO` and `uname -a` report the same version.

## What the script does not do

- it does not create or move tags;
- it does not call `gh`;
- it does not publish to GitHub Packages;
- it does not build binaries for other platforms (hix is i386 only).

This is intentional: building artifacts and publishing are separate decisions.
