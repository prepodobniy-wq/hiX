# Security

## Supported versions

| Version | Status |
|---|---|
| 1.0.x | supported |
| 0.x | unsupported; upgrade to 1.0.x |

hix is an educational and research i386 kernel, not a product for protecting
data. It has no users, file permissions, disk encryption, or production-ready
network security. Do not use it as the only protection for anything valuable.

## Reporting a vulnerability

If a problem could affect other users, such as a ring 3 escape, kernel memory
corruption, pointer-validation bypass, or a flaw in `SYS_crypto`, do **not**
open a public issue first.

1. Contact the maintainer through a GitHub Security Advisory
   (**Security -> Report a vulnerability**) or a private message.
2. Include the version (`uname -a` or `make version`), configuration
   (`config/hix.conf` and `hix.*` parameters), reproduction steps, and the
   COM1 log from `make run-serial`.
3. Allow reasonable time for a fix before publishing details.

If no private channel is available, open an issue without an exploit and ask
for private contact.

## What counts as a vulnerability

- A ring 3 program can access kernel memory, modify another process, or run a
  privileged instruction.
- `qubix_user_range_ok` or `copy_str` can be bypassed so the kernel accesses
  an unchecked user pointer.
- Kernel heap or stack corruption, double-free, or a user-controlled buffer
  overflow.
- A `SYS_crypto` flaw that leaks key material, accepts a forged tag, or
  overflows while copying AAD or payload data.
- A `hix.*` boot parameter breaks a documented security invariant, such as
  disabling pointer validation.

## Not security vulnerabilities

- Missing multi-user isolation, file permissions, full ASLR/NX, or physical
  access protection.
- A kernel panic from a deliberately invalid image or unsupported hardware
  without an exploitation path.
- The documented debug commands `crash`, `panic`, `halt`, and `reboot`.
- Limitations listed in [docs/VERSIONING.md](docs/VERSIONING.md) and
  [README.md](README.md).

## Cryptography

ChaCha20-Poly1305 is implemented in `lib/chacha20_poly1305.c` according to
RFC 8439 and checked by host tests and `cryptotest`. It is an ABI demonstration,
not an audited cryptographic library. Keys are copied into kernel memory and
cleared after the call; user pointers are validated before copying.
See [docs/CRYPTO.md](docs/CRYPTO.md).

## Releases

Release checksums are published in `SHA256SUMS`. Verify them before running a
downloaded `hix.elf` or `hix.iso`. The build and publication process is
described in [docs/RELEASE.md](docs/RELEASE.md).
