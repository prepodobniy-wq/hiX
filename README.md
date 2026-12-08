![hiX Special Edition](docs/screenshots/readme-banners/hix-special-holiday.gif)

# hix — hi is not unix (development has been postponed indefinitely)

hix is a small educational i386 kernel written in freestanding C and basic
x86 assembly. It combines aether tasks and memory management, qubix processes
and shell services, steel text/pixel graphics, and the desk environment.
Current release: **1.0.3**.

| Layer | Responsibility | Source |
|---|---|---|
| **hix** | Boot, interrupts, drivers, panic, printk, and libraries | `arch/`, `kernel/`, `drivers/`, `lib/` |
| **aether** | Tasks, scheduler, IPC, virtual memory, and heap | `aether/` |
| **qubix** | Processes, syscalls, VFS, tty, and shell | `qubix/` |
| **steel** | Console, surfaces, compositor, and pixel mode | `steel/` |
| **desk** | Desktop applications and games | `apps/`, `include/desk/` |

## Screenshots

| Boot splash | Desktop |
|---|---|
| ![hix splash](docs/screenshots/splash.png) | ![hix desktop](docs/screenshots/desktop.png) |
| Shell and snowfall | Graphite desktop |
| ![hix shell](docs/screenshots/shell.png) | ![hix desktop](docs/screenshots/desktop.png) |
| Chess | Animated demo |
| ![hix chess](docs/screenshots/chess.png) | ![hix demo](docs/screenshots/hix-demo.gif) |

The splash and shell frames come directly from QEMU. Desktop and chess frames
come from deterministic host tests.

## Build and run

    make              # build build/hix.elf and, when available, the ISO
    make run          # boot directly with QEMU
    make run-serial   # boot QEMU with an interactive COM1 console
    make run-iso      # boot through GRUB
    make test         # host tests
    make check        # style and Multiboot checks
    make strict       # build with -Werror
    make verify       # host tests and release checks
    make smoke        # QEMU boot and COM1 checks
    make gfxcheck     # test std, VMware, and VGA fallback graphics
    make shots        # render deterministic desktop frames
    make demo         # build and launch the integrated demo
    make version      # print the release version

Required tools are gcc with 32-bit support, nasm, ld, and QEMU. GRUB and
xorriso are additionally required for an ISO image.

The desktop mode is selected in `config/hix.conf`:
`graphics = pixel` selects the lightweight cell renderer, while
`graphics = platinum` selects the current pixel desktop. The setting applies
after a rebuild and reboot.

## Persistent storage and external programs

hix includes an ATA PIO layer and the journaled HIXFS disk format. Host-built
ring 3 ELF programs can be added to a QEMU disk:

    python3 scripts/mkfs.py /tmp/hix.img --add game.elf:game
    QEMU_DISK=/tmp/hix.img make run-serial

Inside the shell, use `ls /games` and `run game`. Programs already present in
`/bin` can be installed persistently with:

    install /bin/primes game

The unified runner supports `scripts/run_qemu --add game.elf:game`.

## Boot and shell

The splash shows the logo, UTC clock, date, memory, crypto status, and a
progress bar. Press any key to skip it. The shell provides line editing,
history, completion, variables, quotes, command lists, redirection, and
seasonal snowfall that avoids occupied console cells.

Useful shell commands include:

    help
    ls, cd, pwd, cat, mkdir, rm, cp, mv, wc, head, grep
    ps, top, free, mem, devtree, irqs, dmesg, sysctl
    run, progs, games, install, demo
    basic, desk, gfx, crypto, screensaver, treeguard
    date, uptime, uname, sleep, reboot, halt, exit

`treeguard` is the native assembly holiday game. Use `a` and `d` to protect
the tree and gifts from the falling goblin; press `q` to quit.

`basic` starts a small Commodore-style BASIC workbench in the TTY. It supports
line-numbered programs, `PRINT`, integer variables, `IF`/`THEN`, `GOTO`,
`RUN`, `LIST`, and HIXFS-backed `SAVE`/`LOAD`.

## Graphics and desktop

With Bochs VBE or VMware SVGA, steel provides a 1024x768x32 pixel surface,
smooth text, a pixel cursor, alpha-blended canvases, and rounded controls.
Without a pixel adapter the system remains fully usable in 80x25 text mode.

The `desk` command starts the desktop. It includes Files, Notes, Calculator,
Clock, System Info, Task List, Term, Minefield, Reversi, Snake, Bricks, and
Chess. `desk chess` opens the chess application directly.

Applications use the public USDK graphics ABI through
`STEEL_CTL_CLIENT_SET`, `STEEL_CTL_CLIENT_DIRTY`, and related calls.

## Configuration

Use `config/hix.conf` or the host helper:

    scripts/hixctl show
    scripts/hixctl splash on|off|seconds N
    scripts/hixctl quiet on|off
    scripts/hixctl graphics pixel|platinum
    scripts/hixctl screensaver stars|matrix|clock|blank
    scripts/hixctl screensaver timeout N

Per-boot overrides can be passed with QEMU:

    qemu-system-i386 -m 128M -kernel build/hix.elf \
        -append 'hix.splash=4 hix.quiet=0 hix.screensaver=matrix'

## Release and documentation

The release number is stored in `include/hix/version.h` and printed by
`make version`. `make release` performs the strict build, host verification,
QEMU smoke test, packaging, and SHA256 generation.

- [Architecture](docs/ARCHITECTURE.md)
- [Boot and configuration](docs/BOOT.md)
- [Installation](docs/INSTALL.md)
- [SDK](docs/SDK.md)
- [Crypto ABI](docs/CRYPTO.md)
- [Release process](docs/RELEASE.md)
- [Versioning](docs/VERSIONING.md)
- [Contributing](CONTRIBUTING.md)
- [Security](SECURITY.md)

## Language policy

Production code is C plus basic x86 assembly. Python and shell are host-side
automation tools. C++ and Rust are not required to build or run hix.

## License

hix is released under [GPL-2.0-only](LICENSE).
