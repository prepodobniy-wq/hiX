# SPDX-License-Identifier: GPL-2.0-only
#
# Host-side unit tests: the portable parts of hix (heap, page allocator, IPC,
# VFS, steel, printf) compiled for the build machine and run there.

CC	?= gcc
CFLAGS	:= -std=gnu11 -g -O1 -Wall -Wextra -Wshadow -Wno-unused-parameter \
	   -DHIX_HOST_TEST -fno-builtin -fno-tree-loop-distribute-patterns \
	   -I../include -I.
BUILD	:= build

LIB	:= ../lib/string.c ../lib/vsprintf.c
MM	:= ../aether/pmm.c ../aether/kalloc.c
TESTS	:= test_lib test_mm test_ipc test_vfs test_steel test_shell test_gfx test_chess test_desk test_sdk
NASM	?= nasm

$(addprefix $(BUILD)/,$(TESTS)): | $(BUILD)
$(BUILD):
	@mkdir -p $@

.PHONY: run clean
run: $(addprefix $(BUILD)/,$(TESTS))
	@set -e; for t in $(TESTS); do echo "== $$t"; $(BUILD)/$$t; done; \
	echo "== test_fastmem (32-bit, string instructions)"; \
	$(MAKE) --no-print-directory $(BUILD)/test_fastmem || exit 1; \
	$(BUILD)/test_fastmem || exit 1; \
	echo "== test_uspace (32-bit, ELF and address spaces)"; \
	$(MAKE) --no-print-directory $(BUILD)/test_uspace || exit 1; \
	$(BUILD)/test_uspace || exit 1; \
	echo "== test_sched (32-bit, real context switches)"; \
	$(MAKE) --no-print-directory $(BUILD)/test_sched || exit 1; \
	$(BUILD)/test_sched || exit 1; \
	echo; echo "all host tests passed"

$(BUILD)/test_lib: test_lib.c stubs.c $(LIB)
$(BUILD)/test_mm: test_mm.c stubs.c $(LIB) $(MM)
$(BUILD)/test_ipc: test_ipc.c stubs.c $(LIB) $(MM) ../aether/ipc.c
# the SDK programs are built with the real compiler, then checked
$(BUILD)/sdk/initfs.bin: $(wildcard ../user/apps/*.c ../user/sdk/*) ../user/demo.hix ../scripts/mkapps.py
	@mkdir -p $(BUILD)/sdk
	python3 ../scripts/mkapps.py $(BUILD)/sdk $(CC) 2>&1 | grep -v "RWX permissions" || true

$(BUILD)/test_sdk: test_sdk.c stubs.c $(LIB) $(MM) ../qubix/vfs.c ../qubix/initfs.c ../lib/elf.c \
	$(BUILD)/sdk/initfs.bin

$(BUILD)/test_vfs: test_vfs.c stubs.c $(LIB) $(MM) ../qubix/vfs.c
$(BUILD)/test_steel: test_steel.c stubs.c $(LIB) $(MM) \
	../kernel/bootconfig.c ../steel/surface.c ../steel/device.c \
	../steel/compositor.c ../steel/console.c

$(BUILD)/test_chess: test_chess.c stubs.c $(LIB) ../apps/chess_rules.c
THEME	:= ../steel/theme.c ../steel/panel.c ../steel/icon_data.c
$(BUILD)/test_gfx: test_gfx.c stubs.c $(LIB) ../steel/canvas.c ../steel/pixdev.c \
	../steel/gfx_data.c $(THEME)
$(BUILD)/test_shell: test_shell.c stubs.c $(LIB) ../qubix/shlib.c

# the desktop and its programs, minus the qubix glue that needs a kernel
DESK	:= $(filter-out ../apps/desk_main.c,$(wildcard ../apps/*.c)) ../lib/hixfetch.c
$(BUILD)/test_desk: test_desk.c stubs.c $(LIB) $(MM) $(DESK) $(THEME) ../steel/surface.c \
	../steel/canvas.c ../steel/pixdev.c ../steel/gfx_data.c ../steel/icon_data.c

# the scheduler test runs the real ctx_switch: build it as a 32-bit program
$(BUILD)/switch.o: ../arch/x86/switch.asm
	@mkdir -p $(BUILD)
	$(NASM) -f elf32 -dHOSTTEST $< -o $@

$(BUILD)/test_sched: test_sched.c stubs32.c $(LIB) $(MM) \
	../aether/sched.c ../aether/task.c ../aether/waitq.c \
	../aether/ipc.c ../aether/clock.c $(BUILD)/switch.o
	@mkdir -p $(BUILD)
	$(CC) -m32 -std=gnu11 -g -O1 -Wall -Wextra -Wno-unused-parameter \
	    -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -no-pie \
	    -fno-tree-loop-distribute-patterns -fno-omit-frame-pointer \
	    -fcf-protection=none -nostdlib -static -DHIX_HOST_TEST -I../include \
	    -I. -o $@ $(filter %.c %.o,$^)

$(BUILD)/test_uspace: test_uspace.c stubs32.c $(LIB) ../lib/elf.c ../aether/uspace.c
	@mkdir -p $(BUILD)
	$(CC) -m32 -std=gnu11 -g -O1 -Wall -Wextra -Wno-unused-parameter \
	    -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -no-pie \
	    -fno-tree-loop-distribute-patterns -fno-omit-frame-pointer \
	    -fcf-protection=none -nostdlib -static -DHIX_HOST_TEST -I../include \
	    -I. -o $@ $(filter %.c %.o,$^)

$(BUILD)/test_fastmem: test_fastmem.c ../lib/fastmem.h
	@mkdir -p $(BUILD)
	$(CC) -m32 -std=gnu11 -g -O2 -Wall -Wextra -ffreestanding -fno-builtin \
	    -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-pie -no-pie \
	    -fcf-protection=none -nostdlib -static -I../include -I. -o $@ test_fastmem.c

$(BUILD)/%:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(filter %.c %.o,$^)

clean:
	rm -rf $(BUILD)
