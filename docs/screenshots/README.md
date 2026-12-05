# Screenshots

The frames correspond to the 1.0.3 UI, are used in the README and are included in the
release package.

| File | Source |
|---|---|
| `splash.png` | QEMU, `splash` from `scripts/smoke.py` (VGA text 720x400) |
| `shell.png` | QEMU, the shell after `hixfetch` (VGA text 720x400) |
| `treeguard.png` | QEMU, the native assembly holiday game (VGA text 720x400) |
| `desktop.png` | exact frame from `tests/test_desk` (1024x768x32) |
| `chess.png` | exact frame from `tests/test_desk`, chess (1024x768x32) |
| `hix-demo.gif` | three-frame overview: splash, shell, Graphite desktop |

Refresh after changing the UI:

    make
    python3 scripts/smoke.py                 # splash, shell, screensaver PPM frames
    make shots                                # desktop frames (requires Pillow)
    convert build/smoke/shots/splash.ppm docs/screenshots/splash.png
    convert build/smoke/shots/shell.ppm docs/screenshots/shell.png
    convert build/smoke/shots/treeguard.ppm docs/screenshots/treeguard.png
    convert docs/screenshots/desktop.png -resize '720x400^' \
        -gravity center -extent 720x400 /tmp/hix-desktop-gif.png
    convert -delay 120 -loop 0 \
        docs/screenshots/splash.png docs/screenshots/shell.png \
        /tmp/hix-desktop-gif.png docs/screenshots/hix-demo.gif

Converting PPM to PNG requires ImageMagick (`convert`); `make shots` uses
Pillow itself, so for desktop frames alone you can run
`tests/build/test_desk` with `DESK_SHOTS=<directory>`. Other QEMU frames can
be captured manually through the QEMU monitor with `screendump`.

The generated desktop frames are checked by the host desktop tests; refresh
the committed PNG and GIF files when the appearance changes intentionally.
