# DOS game probe

hiX executes protected-mode i386 ELF programs. It does not execute DOS
`.COM` or MZ `.EXE` images directly: those require a real-mode PSP,
relocation, BIOS interrupts and DOS services.

The host-side probe is intentionally non-executing:

```sh
make dosprobe IMAGE=duke1.exe
python3 scripts/dosprobe.py --json duke1.exe
```

It reports the format, entry point, relocations, interrupt vectors and common
VGA/DOS signals. The probe never runs untrusted code.

For experiments, build a native ring-3 ELF on the host and add it to HIXFS:

```sh
scripts/run_qemu --reset-disk --add build/user/game.elf:game
```

The archive helper remains available for user-owned DOS data, but it does not
provide a DOS compatibility runtime:

```sh
scripts/run_qemu --reset-disk --game-archive "$HOME/Downloads/duke1.zip"
```
