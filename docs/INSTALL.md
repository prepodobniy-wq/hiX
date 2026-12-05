# Installation and first boot

hix is an i386 kernel. "Installation" here means building `build/hix.elf` and
running it in QEMU directly (`-kernel`) or from a bootable ISO via GRUB.
Installing the system to disk is not needed yet: there is no disk filesystem
or installer.

## What you need on the host

Minimal set (Debian/Ubuntu):

    sudo apt-get install build-essential gcc-multilib nasm \
        python3 qemu-system-x86 grub-pc-bin grub-common xorriso

Fedora:

    sudo dnf install gcc glibc-devel.i686 nasm python3 \
        qemu-system-x86 grub2-tools-extra xorriso

Arch:

    sudo pacman -S base-devel lib32-glibc nasm python3 qemu grub xorriso

Check that the compiler supports `-m32`:

    echo 'int main(void) { return 0; }' | gcc -m32 -x c - -o /tmp/m32 && /tmp/m32
    nasm -v
    qemu-system-i386 --version

The ISO needs `grub-mkrescue` (the `grub-pc-bin` / `grub2-tools-extra`
package) and `xorriso`; `make smoke` needs QEMU. Without `grub-mkrescue`, a
normal `make` still builds the ELF and honestly reports that the ISO was
skipped.

## Building

    make                 # build/hix.elf + build/hix.iso (if GRUB is available)
    make strict          # clean and build with -Werror
    make verify          # host tests, style and Multiboot
    make demo            # build and launch the built-in /bin/demo.hix script
    make smoke           # boot in QEMU and check through COM1
    make version         # version from include/hix/version.h

Useful variables: `V=1` (show commands), `CROSS_COMPILE=i686-elf-`.

## Running

    make run             # QEMU with -kernel, display window
    make run-serial      # the same, COM1 in the current terminal
    make run-iso         # boot via GRUB from build/hix.iso
    make debug           # QEMU with a gdb stub on :1234 and a stop at startup

Inside the shell:

    splash               # show the splash screen again
    screensaver matrix   # run the screensaver manually
    desk                 # desktop
    hixfetch             # system summary
    halt                 # power off the machine

## ISO boot menu

There are five entries in `iso/boot/grub/grub.cfg`:

| Entry | What it sets |
|---|---|
| hix | `hix.splash=on hix.quiet=on` |
| verbose boot | `hix.splash=on hix.quiet=0` |
| no splash, verbose | `hix.splash=0 hix.quiet=0` |
| safe mode | `hix.safe=1` (no splash, quiet or screensaver) |
| serial console | COM1 115200, all input/output to the terminal |

The same parameters can be passed manually: `-append 'hix.splash=0 hix.quiet=0'`
for `-kernel`, or via the `multiboot` line in GRUB. The full list is in
[docs/BOOT.md](BOOT.md).

## Configuration without rebuilding

`config/hix.conf` and `scripts/hixctl` set the defaults that are compiled into
the kernel. `hix.*` parameters on the boot command line override them for one
boot:

    make run                       # values from config/hix.conf
    qemu-system-i386 -m 128M -kernel build/hix.elf \
        -append 'hix.splash=4 hix.quiet=0 hix.screensaver=matrix hix.timeout=60'

`make` regenerates `build/hixconfig.h` itself; there is no need to run the
generator manually.

The desktop renderer is global and build-time configured:
`graphics = pixel` selects the lightweight cell/VGA look, while
`graphics = platinum` selects the current framebuffer theme. Run
`scripts/hixctl graphics pixel|platinum`, rebuild, and boot again to apply it.

## QEMU disk

The kernel includes a small polling ATA PIO driver and a journaled HIXFS mount
for the primary IDE disk.
Create a test image and pass it to the run target:

    dd if=/dev/zero of=/tmp/hix.img bs=1M count=16
    python3 scripts/mkfs.py /tmp/hix.img --add build/user/apps/primes.elf:game
    QEMU_DISK=/tmp/hix.img make run-serial

The boot log should report the detected sector count and mounted game files.
Inside the shell, `ls /games` lists imported programs and `run game` launches
the selected host-built i386 ELF in ring 3. A bundled program can be copied
to persistent storage with `install /bin/primes game`; the next boot imports
it again from `/games`. HIXFS writes payload blocks before committing a
prepared journal and two metadata copies, so an interrupted commit is
recovered on the next mount.

For a single demo command, use `scripts/run_qemu`. It builds the kernel when
needed, creates/reuses the HIXFS image, attaches it to QEMU and connects COM1:

    scripts/run_qemu --reset-disk \
        --add build/user/apps/primes.elf:game
    make demo

To supply a Duke-compatible archive without storing it in the repository,
pass the archive on the host. ZIP and tar archives are accepted; only DOS
executables and episode/data files are copied, and the HIXFS file limits are
checked before the image is written. The current HIXFS image accepts up to 64
files, with a 256 KiB limit per file:

    scripts/run_qemu --reset-disk \
        --game-archive "$HOME/Downloads/duke1.zip"

The archive must contain a `DN1.EXE`, `DN2.EXE` or `DN3.EXE` (or `.COM`) and
matching `*.DN1`, `*.DN2` or `*.DN3` data. The original archive is never
copied into the repository.

Before QEMU starts, `run_qemu` validates the HIXFS metadata copies, payload
hashes and file bounds. It also reports any general archives already stored
on the disk. To run the same check manually:

    make hixfs-check IMAGE=build/hix-demo.img

## If it does not boot

1. Build with full output: `make clean && make V=1`, then
   `make run-serial` and save the COM1 log.
2. Check `make check` (style and Multiboot header) and `make test`.
3. Try safe mode:
   `qemu-system-i386 -m 128M -kernel build/hix.elf -append 'hix.safe=1'` or
   the GRUB **safe mode** entry (without splash, quiet and screensaver). If it
   works, the problem is in early VGA/timers.
4. Make sure QEMU runs with `-vga std` (Bochs VBE, the default in `make run`)
   or `-vga vmware` (VMware SVGA II); both give the 1024x768x32 pixel mode.
   Other adapters keep the 80x25 text mode.
5. Send `build/smoke/serial.log` or the output of `make run-serial`.

`make smoke` is the fastest way to check that the kernel reaches the shell at
all: it starts QEMU without a window, connects to COM1 and runs `uname`,
`crypto`, `kitinfo`, `fstest`, `cryptotest`, `hixfetch`, the screensaver and
`halt`. `make gfxcheck` starts `desk` under QEMU with `-vga std`,
`-vga vmware` and `-vga cirrus` and checks the real console: pixel frames for
the first two, a redraw after F9 and a clean return to text mode after leaving
the desktop.

## Where to look next

- [README.md](../README.md) — project overview and features.
- [docs/BOOT.md](BOOT.md) — splash, quiet, screensavers, `hix.*`.
- [docs/ARCHITECTURE.md](ARCHITECTURE.md) — aether/qubix/steel/gantry layers.
- [docs/CRYPTO.md](CRYPTO.md) — C ChaCha20-Poly1305 and the `SYS_crypto` ABI.
- [docs/RELEASE.md](RELEASE.md) — how a release is built and published.
