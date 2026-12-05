/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Minimal pixel graphics ABI for ring 3 programs.
 *
 * A client grabs the display, registers one ARGB32 surface, marks it dirty,
 * consumes input events, and releases the display. The ABI deliberately
 * exposes no compositor policy or window manager.
 */
#ifndef HIX_SDK_GFX_H
#define HIX_SDK_GFX_H

#include "hix.h"

#define HX_GFX_ABI_VERSION	1

#define HX_GFX_GRAB_TEXT	0
#define HX_GFX_GRAB_PIXELS	1

#define HX_GFX_GRAB		1
#define HX_GFX_UNGRAB		2
#define HX_GFX_EVENT		4
#define HX_GFX_GFXINFO		7
#define HX_GFX_CLIENT_SET	8
#define HX_GFX_CLIENT_CLEAR	9
#define HX_GFX_CLIENT_DIRTY	10

#define HX_GFX_INPUT_KEY	1
#define HX_GFX_INPUT_MOUSE	2

struct hx_gfx_info {
	int width, height;
	int cell_width, cell_height;
	int offset_x, offset_y;
};

struct hx_gfx_event {
	unsigned char type;
	unsigned char mods;
	unsigned short key;
	short x, y;
	short px, py;
	unsigned char buttons;
	unsigned char pad;
};

struct hx_gfx_client {
	int idx;
	int x, y, w, h;
	unsigned long pixels;
	int stride;
};

static inline long hx_gfx_grab(int mode)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_GRAB, mode, 0);
}

static inline long hx_gfx_leave(void)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_UNGRAB, 0, 0);
}

static inline long hx_gfx_info(struct hx_gfx_info *info)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_GFXINFO, (long)info, 0);
}

static inline long hx_gfx_event(struct hx_gfx_event *event, long timeout_ms)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_EVENT, (long)event,
			  timeout_ms);
}

static inline long hx_gfx_client_set(struct hx_gfx_client *client)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_CLIENT_SET, (long)client, 0);
}

static inline long hx_gfx_client_dirty(struct hx_gfx_client *client)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_CLIENT_DIRTY, (long)client, 0);
}

static inline long hx_gfx_client_clear(int idx)
{
	return hx_syscall(HX_SYS_steelctl, HX_GFX_CLIENT_CLEAR, idx, 0);
}

#endif /* HIX_SDK_GFX_H */
