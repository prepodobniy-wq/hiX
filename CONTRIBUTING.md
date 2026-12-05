# Contributing to hix

Thank you for looking at hix. The project is intentionally small and honest:
prefer a small working change with a test over a large unfinished subsystem.

## Before changing code

- Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and
  [docs/CODING-STYLE.md](docs/CODING-STYLE.md).
- For boot, splash, and screensavers, read [docs/BOOT.md](docs/BOOT.md).
- For ring 3 programs and the SDK, read [docs/SDK.md](docs/SDK.md).
- For the C crypto ABI, read [docs/CRYPTO.md](docs/CRYPTO.md).

## Build and verification

    make                 # normal build
    make strict          # -Werror build
    make test            # host tests
    make verify          # style, Multiboot, and host tests
    make smoke           # QEMU boot and COM1 checks

Before a pull request, run at least `make verify`. If the change affects boot
or syscalls, also run `make smoke`.

## Style

- Kernel code is freestanding C11; use tabs, Linux kernel style, and lines
  under 100 columns where practical.
- Every source file starts with `SPDX-License-Identifier: GPL-2.0-only`.
- The production language set is C plus basic x86 assembly. C++ and Rust are
  not part of the build.
- Python and shell are host-side tools only; they never run in ring 0.
- Keep the release number only in `include/hix/version.h`; verify it with
  `make version`.

`make check` verifies indentation, trailing whitespace, line length, SPDX
headers, and the Multiboot header. Prefer a mechanical check over a prose rule
when a rule can be automated.

## Tests

- Kernel and library logic belongs in `tests/` with `-DHIX_HOST_TEST`.
- New ring 3 syscalls need coverage in `tests/test_uspace.c` or
  `tests/test_sdk.c`.
- New qprog or shell behavior belongs in `tests/test_shell.c` or
  `tests/test_desk.c`.
- Intentional graphics changes should refresh the frames with `make shots`.

## Commits and pull requests

- One commit should have one reason for changing the code.
- Use a short imperative subject, for example
  `qubix: fix shell redraw`.
- Describe the checks you ran, including host and QEMU checks when relevant.
- Do not remove other contributors' files or rewrite history without
  agreement.

## Do not

- Add a guest bash; qubix has its own shell.
- Add libc, a general allocator, or a standard library to the kernel.
- Use SSE or MMX in kernel code; the kernel does not save SIMD state.
- Promise disk installation, SMP, or permissions that the code does not
  provide.

## License

Contributions are distributed under GPL-2.0-only, like the rest of the
project; see [LICENSE](LICENSE).
