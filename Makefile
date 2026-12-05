# SPDX-License-Identifier: GPL-2.0-only
#
# hix - hi is not unix. A hybrid kernel for i386.
#
#   make              build build/hix.elf and, if GRUB is present, build/hix.iso
#   make run          boot the kernel in QEMU (no GRUB needed: -kernel)
#   make run-iso      boot the GRUB rescue ISO in QEMU
#   make run-serial   like run, with the serial console on your terminal
#   make demo         boot QEMU with a demo HIXFS disk
#   make run-qemu     same unified runner, with optional --add game.elf:name
#   make test         host-side unit tests (pmm, heap, ipc, vfs, steel, ...)
#   make check        style check + Multiboot header check
#   make shots        render the desktop frames to build/shots/*.png
#   make strict       build with -Werror
#   make config       show config/hix.conf (splash, quiet, screensaver)
#   make version      print the release version from include/hix/version.h
#   make verify       host tests, style, multiboot, crypto, frames
#   make smoke        boot in QEMU and check the shell over COM1
#   make gfxcheck     boot in QEMU -vga std/vmware/cirrus and check the pixels
#   make dosprobe     inspect a DOS COM/MZ image without executing it
#   make hixfs-check  validate a persistent disk and list stored archives
#   make release      strict C build + verify + smoke + release package
#   make help         this list
#
# Boot experience: config/hix.conf, scripts/hixctl (bash), docs/BOOT.md.
# Variable: V=1 verbose, CROSS_COMPILE=i686-elf- to use a cross toolchain.

CROSS_COMPILE ?=
CC	:= $(CROSS_COMPILE)gcc
LD	:= $(CROSS_COMPILE)ld
NASM	:= nasm
QEMU	?= qemu-system-i386
BUILD	:= build

ifeq ($(V),1)
Q :=
else
Q := @
endif

VERSION := $(shell sed -n 's/^\#define HIX_RELEASE[[:space:]]*"\(.*\)"/\1/p' include/hix/version.h)

# --- flags --------------------------------------------------------------

WARN	:= -Wall -Wextra -Wshadow -Wno-unused-parameter
ifeq ($(STRICT),1)
WARN	+= -Werror
endif

CFLAGS	:= -m32 -march=i686 -std=gnu11 -O2 -g \
	   -ffreestanding -fno-builtin -nostdinc -isystem $(shell $(CC) -print-file-name=include) \
	   -fno-stack-protector -fno-pic -fno-pie -fcf-protection=none \
	   -fno-asynchronous-unwind-tables -fno-omit-frame-pointer \
	   -fno-tree-loop-distribute-patterns -fno-common \
	   -mno-sse -mno-mmx -mno-sse2 -mno-80387 -mno-red-zone \
	   $(WARN) -Iinclude -I$(BUILD) -MMD -MP

NASMFLAGS := -f elf32 -g -F dwarf -I$(BUILD)/user/

LDFLAGS	:= -m elf_i386 -T linker.ld -nostdlib -z noexecstack \
	   --build-id=none --gc-sections \
	   $(shell $(LD) --help 2>/dev/null | grep -q no-warn-rwx && echo --no-warn-rwx-segments)

# --- build-time configuration ------------------------------------------
#
# config/hix.conf is the single place for the boot experience: splash, quiet
# boot, screensaver. scripts/hixctl validates it and writes the C header that
# the kernel includes as <hixconfig.h>. "make" and "scripts/hixctl build" do
# the same thing; the script only adds the friendly front end.

CONFIG		:= config/hix.conf
CONFIG_H	:= $(BUILD)/hixconfig.h

$(CONFIG_H): $(CONFIG) scripts/hixctl
	@echo "  CONF    $@"
	$(Q)bash scripts/hixctl gen-config $(CONFIG) $@

# --- sources ------------------------------------------------------------

C_SRCS	:= $(wildcard arch/x86/*.c kernel/*.c aether/*.c qubix/*.c \
		      steel/*.c drivers/*.c lib/*.c apps/*.c gantry/*.c \
		      gantry/tweaks/*.c)
ASM_SRCS := $(wildcard arch/x86/*.asm)
OBJS	:= $(addprefix $(BUILD)/,$(C_SRCS:.c=.o) \
			 $(ASM_SRCS:.asm=.asm.o))
DEPS	:= $(OBJS:.o=.d)


# --- targets ------------------------------------------------------------

.PHONY: all kernel iso run run-iso run-serial demo run-qemu debug test check strict shots \
	clean distclean help config version verify smoke dosprobe hixfs-check release
.DEFAULT_GOAL := all

all: kernel
	$(Q)if command -v grub-mkrescue >/dev/null 2>&1 || \
	      command -v grub2-mkrescue >/dev/null 2>&1; then \
		$(MAKE) --no-print-directory iso; \
	else \
		echo "  (grub-mkrescue not found: skipping the ISO, use 'make run')"; \
	fi

kernel: $(BUILD)/hix.elf

$(BUILD)/hix.elf: $(OBJS) linker.ld
	@echo "  LD      $@"
	$(Q)$(LD) $(LDFLAGS) -o $@ $(OBJS)
	$(Q)$(CROSS_COMPILE)size $@ 2>/dev/null || true

$(BUILD)/%.o: %.c | $(CONFIG_H)
	@echo "  CC      $<"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.asm.o: %.asm
	@echo "  NASM    $<"
	@mkdir -p $(dir $@)
	$(Q)$(NASM) $(NASMFLAGS) $< -o $@

# ring 3 demo programs: flat ELF images built by nasm, embedded by ublob.asm
USER_ELFS := $(addprefix $(BUILD)/user/,hello.elf fault.elf probe.elf treeguard.elf)

$(BUILD)/user/%.elf: user/%.asm user/elfhdr.inc
	@echo "  NASM    $<"
	@mkdir -p $(dir $@)
	$(Q)$(NASM) -f bin -I. $< -o $@

# SDK programs (user/apps) and the initfs archive that is unpacked into /bin
$(BUILD)/user/initfs.bin: $(wildcard user/apps/*.c user/sdk/*) user/demo.hix scripts/mkapps.py \
		include/hix/kitabi.h include/hix/cryptoabi.h include/hix/netabi.h
	@echo "  MKAPPS  $@"
	@mkdir -p $(dir $@)
	$(Q)python3 scripts/mkapps.py $(BUILD)/user $(CC) 2>&1 | grep -v "RWX permissions" || true
	$(Q)test -s $@

$(BUILD)/arch/x86/ublob.asm.o: $(USER_ELFS) $(BUILD)/user/initfs.bin

iso: $(BUILD)/hix.iso

$(BUILD)/hix.iso: $(BUILD)/hix.elf iso/boot/grub/grub.cfg
	@echo "  ISO     $@"
	$(Q)rm -rf $(BUILD)/isoroot && mkdir -p $(BUILD)/isoroot/boot/grub
	$(Q)cp $(BUILD)/hix.elf $(BUILD)/isoroot/boot/hix.elf
	$(Q)cp iso/boot/grub/grub.cfg $(BUILD)/isoroot/boot/grub/grub.cfg
	$(Q)(grub-mkrescue -o $@ $(BUILD)/isoroot || \
	     grub2-mkrescue -o $@ $(BUILD)/isoroot) >/dev/null 2>&1

QEMU_FLAGS := -m 128M
ifneq ($(strip $(QEMU_DISK)),)
QEMU_FLAGS += -drive file=$(QEMU_DISK),format=raw,if=ide
endif

run: kernel
	$(QEMU) $(QEMU_FLAGS) -kernel $(BUILD)/hix.elf

run-serial: kernel
	$(QEMU) $(QEMU_FLAGS) -kernel $(BUILD)/hix.elf -serial stdio

demo: kernel
	@scripts/run_qemu --no-build

run-qemu:
	@scripts/run_qemu

run-iso: iso
	$(QEMU) $(QEMU_FLAGS) -cdrom $(BUILD)/hix.iso

debug: kernel
	$(QEMU) $(QEMU_FLAGS) -kernel $(BUILD)/hix.elf -serial stdio -s -S

strict:
	$(MAKE) clean
	$(MAKE) STRICT=1 kernel

test:
	$(MAKE) -C tests run

config:
	@bash scripts/hixctl show

version:
	@echo $(VERSION)

# Sequential on purpose: several of these targets share tests/build and
# build/ppm, and `make -j verify` must not race them.
verify:
	$(MAKE) --no-print-directory check
	$(MAKE) --no-print-directory test
	@echo "verify: all checks passed"

smoke: kernel
	@python3 scripts/smoke.py

dosprobe:
	@test -n "$(IMAGE)" || { echo "usage: make dosprobe IMAGE=path/to/game.exe" >&2; exit 2; }
	@python3 scripts/dosprobe.py "$(IMAGE)"

hixfs-check:
	@test -n "$(IMAGE)" || { echo "usage: make hixfs-check IMAGE=build/hix-demo.img" >&2; exit 2; }
	@python3 scripts/hixfs-check.py "$(IMAGE)"

# The three adapters hix knows: Bochs VBE, VMware SVGA II and the VGA text
# fallback. Each boot opens desk and checks the actual QEMU console.
gfxcheck: kernel
	@python3 scripts/gfxcheck.py --vga std
	@python3 scripts/gfxcheck.py --vga vmware
	@python3 scripts/gfxcheck.py --vga cirrus

release:
	@scripts/release.sh

shots:
	@python3 scripts/shots.py

check: kernel
	@scripts/check-style.sh
	@python3 scripts/check-multiboot.py $(BUILD)/hix.elf

PPMDIR := $(BUILD)/ppm
define render_ppm
	$(Q)rm -rf $(PPMDIR) && mkdir -p $(PPMDIR)
	$(Q)$(MAKE) --no-print-directory -C tests build/test_desk >/dev/null
	$(Q)DESK_SHOTS=$(abspath $(PPMDIR)) tests/build/test_desk >/dev/null
endef

clean:
	rm -rf $(BUILD)
	$(MAKE) -C tests clean

distclean: clean

help:
	@sed -n '2,/^$$/p' Makefile | sed 's/^# \{0,1\}//'

-include $(DEPS)
