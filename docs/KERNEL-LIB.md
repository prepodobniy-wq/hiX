# Writing code for hix: libraries and Tweaks

Three ways to add your own, from simple to deep.

## 1. Ring 3 program (user/apps, libhix)

A file `user/apps/name.c`, `main(argc, argv)`, `make` — the program is in
`/bin`. Safe: if the program crashes, the kernel survives. See SDK.md.

## 2. Tweak: a system extension in C

A tweak connects to a running system through events, properties and services
and is enabled with `tweak on <name>` without a reboot. The file `gantry/tweaks/my.c`:

```c
#include <gantry/tweak.h>

static int hello_enable(void) { return gantry_subscribe("proc.spawn", hello_event, 0); }
static void hello_disable(void) { gantry_unsubscribe("hello"); }
static void hello_event(const char *topic, long value, void *arg)
{
	(void)topic; (void)arg;
	pr_info("hi, pid %ld\n", value);
}
GANTRY_TWEAK("hello", hello_enable, hello_disable);
```

Examples are in `gantry/tweaks/procwatch.c`. What is available inside:

| What | Where | Why |
|---|---|---|
| `Notifier::subscribe/post` | `gantry/kit.h` | events (`proc.spawn`, `proc.exit`, `tweak.on`, custom topics) |
| `Properties::set/get` | `gantry/kit.h` | shared property tree, visible from ring 3 via `kit.prop` |
| `Services::publish` + `Service::call` | `gantry/kit.h` | your own callable service (Kit) |
| `Driver` + `GANTRY_DRIVER` | `gantry/gantry.h` | driver with score-based matching |
| `Registry` / `Node` | `gantry/gantry.h` | device and service tree |
| `kmalloc/kfree`, `list.h`, `spinlock.h`, `printk` | `hix/*`, `aether/*` | standard kernel facilities |

Rules: an event handler may run in the context of any thread, so it must not
block. Tweaks are explicit C records and use the normal kernel allocators.

## 4. Kernel (hix, aether, qubix, steel)

Pure C, Linux coding style, `make check` verifies the style. Add new modules
together with a host test in `tests/`.

## Limitations

Tweaks are compiled into the image: they are not loadable modules. Loadable
`.ko`-like extensions will require an ELF relocator in the kernel and a stable
ABI; that is on the roadmap.
