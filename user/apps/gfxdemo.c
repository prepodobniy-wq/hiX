// SPDX-License-Identifier: GPL-2.0-only
/* Minimal USDK pixel client: a surface, one dirty update, and input. */
#include "../sdk/gfx.h"

#define DEMO_W	160
#define DEMO_H	90

static unsigned int pixels[DEMO_W * DEMO_H];

int main(int argc, char **argv)
{
	struct hx_gfx_info info;
	struct hx_gfx_client client;
	struct hx_gfx_event event;
	int x, y;
	long ret;

	(void)argc;
	(void)argv;
	ret = hx_gfx_grab(HX_GFX_GRAB_PIXELS);
	if (ret < 1) {
		hx_puts("gfxdemo: pixel display unavailable\n");
		return ret < 0 ? 1 : 0;
	}
	if (hx_gfx_info(&info)) {
		hx_puts("gfxdemo: cannot query display\n");
		hx_gfx_leave();
		return 1;
	}
	for (y = 0; y < DEMO_H; y++)
		for (x = 0; x < DEMO_W; x++)
			pixels[y * DEMO_W + x] =
				((unsigned int)(x * 255 / DEMO_W) << 16) |
				((unsigned int)(y * 255 / DEMO_H) << 8) |
				0x40;
	client.idx = 0;
	client.x = (info.width - DEMO_W) / 2;
	client.y = (info.height - DEMO_H) / 2;
	client.w = DEMO_W;
	client.h = DEMO_H;
	client.pixels = (unsigned long)pixels;
	client.stride = DEMO_W;
	ret = hx_gfx_client_set(&client);
	if (ret) {
		hx_puts("gfxdemo: surface rejected\n");
		hx_gfx_leave();
		return 1;
	}
	hx_gfx_client_dirty(&client);
	hx_gfx_event(&event, 1000);
	hx_gfx_client_clear(client.idx);
	hx_gfx_leave();
	hx_printf("gfxdemo: %dx%d surface presented\n", info.width, info.height);
	return 0;
}
