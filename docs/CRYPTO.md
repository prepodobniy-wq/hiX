# Cryptography in the kernel

hix keeps cryptography in freestanding C. `lib/chacha20_poly1305.c` implements
ChaCha20-Poly1305 (RFC 8439); no foreign runtime or external library is linked
into the kernel.

## Files and ABI

| File | Role |
|---|---|
| `lib/chacha20_poly1305.c` | ChaCha20, Poly1305 and AEAD implementation |
| `include/hix/cryptoabi.h` | shared `SYS_crypto` request ABI |
| `qubix/crypto.c` | ring 3 pointer checks, copies and key wiping |
| `qubix/syscall.c` | `SYS_crypto` dispatcher and `hix.crypto` sysctl |
| `user/sdk/hix.h` | `hx_crypto()` wrapper |
| `user/apps/cryptotest.c` | seal/open and forged-tag checks |

The implementation is compiled with the same freestanding C flags as the rest
of the kernel. SIMD and floating-point instructions are disabled globally.

## Building and checking

    make strict
    make test
    make smoke

The shell command `crypto` runs the kernel self-test. `cryptotest` exercises the
ring 3 ABI, including invalid pointers and a modified authentication tag.
Errors include `-EINVAL`, `-EFAULT`, `-ENOMEM` and `-EBADMSG`.

The kernel never passes user pointers into the cipher. `qubix/crypto.c` checks
the address range, copies inputs into kernel memory, invokes the C routines,
wipes key material and copies only the result back to the process.
