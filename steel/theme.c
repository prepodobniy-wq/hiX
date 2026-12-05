// SPDX-License-Identifier: GPL-2.0-only
/*
 * steel theme: Graphite Workstation, the look of the pixel desktop.
 * See steel/theme.h.
 *
 * Every function here draws one grid cell (12x28 pixels) or a clipped slice
 * of something larger: a pinstriped title bar, a rounded button and a
 * centred label are all drawn once per cell they cover, with the clip
 * rectangle set to that cell. That keeps the display's redraw logic simple
 * (it only compares cells) and makes windows cover each other correctly.
 *
 * Integer arithmetic only: the kernel is built without an FPU.
 */
#include <hix/kernel.h>
#include <steel/pixdev.h>
#include <steel/theme.h>

extern const char *const theme_icon_names[];
extern const u32 theme_icon_px[][48 * 48];


static const int CW = PIX_CELL_W;
static const int CH = PIX_CELL_H;
static const int ICON_PX = 48;
static const int ICON_COUNT = 13;

#define rgb(r, g, b) GFX_RGB(r, g, b)

/* Graphite: dark chrome, cool highlights, and a restrained teal focus color. */
static const u32 PLATINUM = rgb(54, 58, 66);
static const u32 PLATINUM_OFF = rgb(70, 76, 86);
static const u32 SURFACE = rgb(24, 30, 38);
static const u32 SURFACE_ALT = rgb(30, 38, 48);
static const u32 LIGHT = rgb(224, 231, 239);
static const u32 STRIPE = rgb(84, 92, 104);
static const u32 SHADE = rgb(34, 40, 48);
static const u32 INSET = rgb(16, 22, 30);
static const u32 EDGE = rgb(6, 10, 16);
static const u32 EDGE_OFF = rgb(96, 104, 116);
static const u32 INK = rgb(232, 238, 245);
static const u32 INK_OFF = rgb(148, 158, 172);
static const u32 ACCENT = rgb(32, 176, 168);

u32 lerp(u32 a, u32 b, unsigned int t)			/* t: 0..255 */
{
	return gfx_mix(a, b, t);
}
/* ---- the wallpaper ---------------------------------------------------- */

u32 hash2(int x, int y)
{
	u32 h = (u32)x * 374761393u + (u32)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

/* the horizon: y of the top of the land at column x */
int horizon(int x)
{
	int h = 612;

	if (x > 190 && x < 560) {			/* the big mesa, with steps */
		int edge = x < 375 ? x - 190 : 560 - x;

		h = 552;
		if (edge < 34)
			h += (34 - edge) * 28 / 34;
		if (x > 430 && x < 470)
			h -= 6;
	} else if (x >= 560 && x < 700) {		/* a long low ridge */
		h = 590 + (x - 560) / 12;
	} else if (x > 760 && x < 880) {		/* a second butte */
		int edge = x < 820 ? x - 760 : 880 - x;

		h = 580 + max(0, 30 - edge) * 32 / 30;
	} else if (x <= 190) {
		h = 606 - x / 24;
	}
	return h;
}

u32 wall_px(int x, int y)
{
	static const u32 sky_top = rgb(6, 8, 34);
	static const u32 sky_low = rgb(46, 44, 120);
	static const u32 ridge = rgb(14, 14, 44);
	static const u32 sand = rgb(24, 30, 92);
	int hz = horizon(x);
	u32 c;

	if (y >= hz) {
		/* the land: deep blue, a lighter band near the front, a few rocks */
		c = lerp(ridge, sand, (unsigned int)min(255, (y - hz) * 8));
		if (y > 690)
			c = lerp(c, rgb(34, 42, 112), (unsigned int)((y - 690) * 3));
		if (y > 640 && y < 700) {
			static const short rx[5] = { 90, 250, 560, 700, 960 };
			static const short ry[5] = { 676, 690, 664, 686, 672 };
			int i;

			for (i = 0; i < 5; i++) {
				int dx = x - rx[i], dy = (y - ry[i]) * 3;

				if (dx * dx + dy * dy < 15 * 15)
					c = lerp(c, rgb(40, 50, 128), 200);
			}
		}
		return c;
	}

	{
		/* the sky: darker overhead, a violet glow towards the horizon */
		int t = y * 255 / 620;
		int d = x * 3 + y * 2 - 2300;		/* distance from the milky band */
		u32 h = hash2(x, y);
		int density = d > -260 && d < 260 ? 4 : 1;	/* more stars in the band */
		u32 b;

		c = lerp(sky_top, sky_low, (unsigned int)(t * t / 255));
		if (d > -520 && d < 520)
			c = lerp(c, rgb(70, 70, 150), (unsigned int)(24 - abs(d) / 24));
		if ((h & 0x3FF) < (u32)(5 * density)) {		/* a star */
			b = 150 + ((h >> 12) & 0x7F);
			return lerp(c, rgb(b, b, (unsigned)min(255, (int)b + 30)), 220);
		}
		/* bright stars have little arms */
		{
			static const int nb[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
			int i;

			for (i = 0; i < 4; i++) {
				u32 g = hash2(x + nb[i][0], y + nb[i][1]);

				if ((g & 0x3FF) < (u32)(5 * density) && ((g >> 20) & 15) < 3)
					return lerp(c, LIGHT, 110);
			}
		}
	}
	return c;
}

/* ---- small helpers ----------------------------------------------------- */

struct Cell {
	struct gfx_canvas *fb;
	int x, y;
	int cx, cy;
	const steel_cell_t *cells;
	int cols, rows;
	steel_cell_t cell;
};

static unsigned int cell_role(const struct Cell *c)
{
	return TR_ID(STEEL_ROLE(c->cell));
}
static unsigned int cell_aux(const struct Cell *c) { return STEEL_AUX(c->cell); }
static void cell_fill(const struct Cell *c, int dx, int dy, int w, int h,
		      u32 color)
{
	gfx_fill(c->fb, c->x + dx, c->y + dy, w, h, color);
}
static void cell_clip(const struct Cell *c) { gfx_clip_set(c->fb, c->x, c->y, CW, CH); }
static void cell_unclip(const struct Cell *c) { gfx_clip_reset(c->fb); }

/* a character of the cell font in colour @c */
void glyph(const struct Cell *c, int ch, u32 color)
{
	const u8 *g = gfx_font_cell.alpha + ch * CW * CH;

	gfx_mask(c->fb, c->x, c->y, g, CW, CH, CW, color, 255);
}

steel_cell_t at(const struct Cell *c, int cx, int cy)
{
	if (cx < 0 || cy < 0 || cx >= c->cols || cy >= c->rows)
		return 0;
	return c->cells[cy * c->cols + cx];
}

/* the extent of the run of cells with the same run key as this one */
void run_extent(const struct Cell *c, int *first, int *last)
{
	unsigned int key = theme_run_key(c->cell);

	*first = *last = c->cx;
	while (theme_run_key(at(c, *first - 1, c->cy)) == key)
		(*first)--;
	while (theme_run_key(at(c, *last + 1, c->cy)) == key)
		(*last)++;
}

/* the text of a run: the characters of its text cells, trimmed */
int run_text(const struct Cell *c, int first, int last, char *buf, int size)
{
	int n = 0, i, start = 0;
	unsigned int role = cell_role(c);

	for (i = first; i <= last && n < size - 1; i++) {
		steel_cell_t k = at(c, i, c->cy);
		bool text = true;

		if (role == TR_BUTTON)
			text = BA_PART(STEEL_AUX(k)) == BP_BODY;
		if (text)
			buf[n++] = (char)STEEL_CH(k);
	}
	buf[n] = '\0';
	while (buf[start] == ' ')
		start++;
	while (n > start && buf[n - 1] == ' ')
		buf[--n] = '\0';
	if (start)
		memmove(buf, buf + start, (size_t)(n - start + 1));
	return n - start;
}

/* ---- title bars --------------------------------------------------------- */

void box_glyph(const struct Cell *c, bool active, int kind)
{
	int bx = c->x + 1, by = c->y + 9;

	if (!active)
		return;
	gfx_fill(c->fb, bx - 1, by - 1, 12, 12, PLATINUM);	/* clear halo */
	gfx_fill(c->fb, bx, by, 10, 10, EDGE);
	gfx_vgrad(c->fb, bx + 1, by + 1, 8, 8, LIGHT, SHADE);
	if (kind == TP_ZOOM)
		gfx_frame(c->fb, bx + 3, by + 3, 4, 4, EDGE);
	else if (kind == TP_COLLAPSE)
		gfx_fill(c->fb, bx + 2, by + 4, 6, 2, EDGE);
}

void draw_title(const struct Cell *c)
{
	unsigned int aux = cell_aux(c), part = TA_PART(aux);
	bool active = aux & TA_ACTIVE;
	int r;

	if (active) {
		cell_fill(c, 0, 0, CW, CH, PLATINUM);
		cell_fill(c, 0, 0, CW, 1, EDGE);
		cell_fill(c, 0, 1, CW, 1, LIGHT);
		if (part != TP_TEXT)
			for (r = 5; r < 23; r += 2) {
				cell_fill(c, 0, r, CW, 1, LIGHT);
				cell_fill(c, 0, r + 1, CW, 1, STRIPE);
			}
		cell_fill(c, 0, CH - 2, CW, 1, SHADE);
	} else {
		cell_fill(c, 0, 0, CW, CH, PLATINUM_OFF);
		cell_fill(c, 0, 0, CW, 1, EDGE_OFF);
		cell_fill(c, 0, 1, CW, 1, LIGHT);
	}
	cell_fill(c, 0, CH - 1, CW, 1, active ? INSET : EDGE_OFF);
	if (aux & TA_FIRST) {
		cell_fill(c, 0, 0, 1, CH, active ? EDGE : EDGE_OFF);
		cell_fill(c, 1, 1, 1, CH - 3, LIGHT);
	}
	if (aux & TA_LAST) {
		cell_fill(c, CW - 1, 0, 1, CH, active ? EDGE : EDGE_OFF);
		cell_fill(c, CW - 2, 1, 1, CH - 3, SHADE);
	}

	if (part == TP_CLOSE || part == TP_ZOOM || part == TP_COLLAPSE) {
		box_glyph(c, active, (int)part);
	} else if (part == TP_TEXT) {
		int first, last, n, w;
		char buf[48];

		run_extent(c, &first, &last);
		n = run_text(c, first, last, buf, sizeof(buf));
		if (n) {
			int span = (last - first + 1) * CW;
			int ty = c->y + (CH - gfx_font_uib.h) / 2 + 1;

			w = gfx_text_width(&gfx_font_uib, buf);
			if (w > span - 4)
				w = span - 4;
			cell_clip(c);
			gfx_text(c->fb, &gfx_font_uib, (first - c->cx) * CW + c->x +
				 (span - w) / 2, ty, buf,
				 active ? LIGHT : INK_OFF);
			cell_unclip(c);
		}
	}
}

/* ---- frames --------------------------------------------------------------- */

void draw_frame(const struct Cell *c)
{
	unsigned int aux = cell_aux(c);
	bool active = aux & FA_ACTIVE;
	bool flat = aux & FA_FLAT;
	u32 edge = active || flat ? EDGE : EDGE_OFF;

	if (flat) {
		cell_fill(c, 0, 0, CW, CH, SURFACE);
		if (aux & FS_L)
			cell_fill(c, 0, 0, 1, CH, edge);
		if (aux & FS_R)
			cell_fill(c, CW - 1, 0, 1, CH, edge);
		if (aux & FS_T)
			cell_fill(c, 0, 0, CW, 1, edge);
		if (aux & FS_B)
			cell_fill(c, 0, CH - 1, CW, 1, edge);
		return;
	}
	cell_fill(c, 0, 0, CW, CH, active ? PLATINUM : PLATINUM_OFF);
	if (aux & FS_L) {
		cell_fill(c, 0, 0, 1, CH, edge);
		cell_fill(c, 1, 0, 1, CH, LIGHT);
		cell_fill(c, CW - 1, 0, 1, CH,
			  active ? INSET : EDGE_OFF);	/* the client's edge */
	}
	if (aux & FS_R) {
		cell_fill(c, CW - 1, 0, 1, CH, edge);
		cell_fill(c, CW - 2, 0, 1, CH, SHADE);
		cell_fill(c, 0, 0, 1, CH, active ? INSET : EDGE_OFF);
	}
	if (aux & FS_B) {
		/* a status bar: a lighter strip with the client's edge above it */
		cell_fill(c, 0, 0, CW, 1, active ? INSET : EDGE_OFF);
		cell_fill(c, 0, CH - 1, CW, 1, edge);
		cell_fill(c, 0, CH - 2, CW, 1, SHADE);
		if (aux & FS_L) {
			cell_fill(c, 0, 0, 1, CH, edge);
			cell_fill(c, 1, 1, 1, CH - 3, LIGHT);
		}
		if (aux & FS_R) {
			cell_fill(c, CW - 1, 0, 1, CH, edge);
			cell_fill(c, CW - 2, 1, 1, CH - 3, SHADE);
		}
	}
}

/* ---- menus ----------------------------------------------------------------- */

void draw_menubar(const struct Cell *c)
{
	bool sel = cell_aux(c) & MB_SELECTED;
	int ch = STEEL_CH(c->cell);

	if (sel) {
		cell_fill(c, 0, 0, CW, CH, ACCENT);
	} else {
		gfx_vgrad(c->fb, c->x, c->y, CW, CH - 1,
			  PLATINUM_OFF, PLATINUM);
		cell_fill(c, 0, CH - 1, CW, 1, SHADE);
	}
	if (ch != ' ' && ch != 0)
		glyph(c, ch, sel ? LIGHT : INK);
}

void draw_drop(const struct Cell *c)
{
	unsigned int kind = cell_aux(c);
	int ch = STEEL_CH(c->cell);
	u32 text = INK;

	cell_fill(c, 0, 0, CW, CH, SURFACE);
	if (kind == DP_SELECTED) {
		cell_fill(c, 0, 0, CW, CH, ACCENT);
		text = LIGHT;
	} else if (kind == DP_DISABLED) {
		text = INK_OFF;
	} else if (kind == DP_SEPARATOR) {
		cell_fill(c, 0, CH / 2 - 1, CW, 1, SHADE);
		cell_fill(c, 0, CH / 2, CW, 1, LIGHT);
		return;
	}
	if (ch != ' ' && ch != 0)
		glyph(c, ch, text);
}

/* ---- buttons ----------------------------------------------------------------- */

void draw_button(const struct Cell *c)
{
	unsigned int aux = cell_aux(c);
	bool dflt = aux & BA_DEFAULT;
	int first, last, n;
	char buf[40];
	int x0, w, y0 = c->y + 3, h = CH - 6;

	cell_fill(c, 0, 0, CW, CH,
		  aux & BA_ON_GRAY ? SURFACE_ALT : SURFACE);
	run_extent(c, &first, &last);
	x0 = c->x + (first - c->cx) * CW + 2;
	w = (last - first + 1) * CW - 4;

	cell_clip(c);
	if (dflt)
		gfx_rrect(c->fb, x0 - 2, y0 - 2, w + 4, h + 4, 9, ACCENT, 255);
	gfx_rrect(c->fb, x0, y0, w, h, 7, EDGE, 255);
	gfx_rrect(c->fb, x0 + 1, y0 + 1, w - 2, h - 2, 6, STRIPE, 255);
	gfx_rrect(c->fb, x0 + 2, y0 + 2, w - 4, (h - 4) / 2, 5, LIGHT, 150);
	n = run_text(c, first, last, buf, sizeof(buf));
	if (n) {
		const struct gfx_font *f = dflt ? &gfx_font_uib : &gfx_font_ui;
		int tw = gfx_text_width(f, buf);

		gfx_text(c->fb, f, x0 + (w - tw) / 2, y0 + (h - f->h) / 2 + (dflt ? 0 : 1),
			 buf, INK);
	}
	cell_unclip(c);
}

/* ---- icons and labels ---------------------------------------------------------- */

void draw_icon(const struct Cell *c)
{
	int col = (STEEL_CH(c->cell) >> 4) & 7, row = STEEL_CH(c->cell) & 15;
	bool desk = STEEL_CH(c->cell) & TI_DESKTOP;
	unsigned int id = cell_aux(c);
	int ox = (col - 1) * CW;		/* the picture is 4 of the 6 cells wide */
	int oy = row * CH - (TI_CELLS_H * CH - ICON_PX) / 2;
	const u32 *src;
	int sy;

	if (desk)
		theme_wallpaper(c->fb, c->x, c->y, CW, CH);
	else
		cell_fill(c, 0, 0, CW, CH, SURFACE);
	if (id >= ICON_COUNT)
		id = 0;
	src = theme_icon_px[id];
	for (sy = 0; sy < CH; sy++) {
		int iy = oy + sy, sx;

		if (iy < 0 || iy >= ICON_PX)
			continue;
		for (sx = 0; sx < CW; sx++) {
			int ix = ox + sx;
			u32 p;
			unsigned int a;

			if (ix < 0 || ix >= ICON_PX)
				continue;
			p = src[iy * ICON_PX + ix];
			a = p >> 24;
			if (a)
				gfx_plot(c->fb, c->x + sx, c->y + sy, p & 0xFFFFFF, a);
		}
	}
}

/* the text of each label seen in full, so that a covered label keeps its place */
typedef struct LabelMemo {
	bool used;
	int cx, cy;
	char text[24];
} LabelMemo;
LabelMemo label_memo[24];
unsigned int label_next;

LabelMemo *memo_find(int cx, int cy)
{
	unsigned int i;

	for (i = 0; i < sizeof(label_memo) / sizeof(label_memo[0]); i++)
		if (label_memo[i].used && label_memo[i].cx == cx && label_memo[i].cy == cy)
			return &label_memo[i];
	return NULL;
}

void draw_label(const struct Cell *c)
{
	unsigned int aux = cell_aux(c);
	bool sel = aux & TL_SELECTED, desk = aux & TL_ON_DESKTOP;
	int first, last, n, span = TL_SPAN * CW, tw, tx, ty;
	int x0 = c->cx - (int)TL_GET_INDEX(aux);		/* first cell of the whole label */
	char buf[24];
	const struct gfx_font *f = &gfx_font_ui;
	LabelMemo *m;

	if (desk)
		theme_wallpaper(c->fb, c->x, c->y, CW, CH);
	else
		cell_fill(c, 0, 0, CW, CH, SURFACE);
	run_extent(c, &first, &last);
	n = run_text(c, first, last, buf, sizeof(buf));
	m = memo_find(x0, c->cy);
	if (first == x0 && last == x0 + TL_SPAN - 1) {
		if (!m) {		/* a new label: take the oldest slot */
			m = &label_memo[label_next++ % (sizeof(label_memo) /
							sizeof(label_memo[0]))];
			m->used = true;
			m->cx = x0;
			m->cy = c->cy;
		}
		strlcpy(m->text, buf, sizeof(m->text));
	} else if (m) {
		strlcpy(buf, m->text, sizeof(buf));
		n = (int)strlen(buf);
	}
	if (!n)
		return;
	tw = gfx_text_width(f, buf);
	if (tw > span - 4)
		tw = span - 4;
	tx = c->x + (x0 - c->cx) * CW + (span - tw) / 2;
	ty = c->y + (CH - f->h) / 2 + 1;

	cell_clip(c);
	if (sel)
		gfx_rrect(c->fb, tx - 5, c->y + 3, tw + 10, CH - 6, 6, ACCENT, 255);
	if (desk && !sel)
		gfx_text(c->fb, f, tx + 1, ty + 1, buf, rgb(0, 16, 24));
	gfx_text(c->fb, f, tx, ty, buf, sel || desk ? LIGHT : INK);
	cell_unclip(c);
}


/* ---- the C interface ---------------------------------------------------------------- */


bool theme_is_wallpaper(steel_cell_t cell)
{
	return TR_ID(STEEL_ROLE(cell)) == TR_NONE && STEEL_AT(cell) == THEME_DESKTOP_ATTR &&
	       (STEEL_CH(cell) == ' ' || STEEL_CH(cell) == 0);
}

unsigned int theme_run_key(steel_cell_t cell)
{
	unsigned int role = TR_ID(STEEL_ROLE(cell)), aux = STEEL_AUX(cell);

	switch (role) {
	case TR_TITLE:
		return TA_PART(aux) == TP_TEXT ? 0x100u | (aux & TA_ACTIVE) : 0;
	case TR_BUTTON:
		return 0x200u | (aux & BA_DEFAULT);
	case TR_LABEL:
		return 0x300u | (aux & 3u);
	default:
		return 0;
	}
}

void theme_wallpaper(struct gfx_canvas *fb, int x, int y, int w, int h)
{
	int ix, iy;

	for (iy = y; iy < y + h; iy++)
		for (ix = x; ix < x + w; ix++)
			gfx_plot(fb, ix, iy, wall_px(ix, iy), 255);
}

void theme_draw_cell(struct gfx_canvas *fb, int px, int py, int cx, int cy,
		     const steel_cell_t *cells, int cols, int rows)
{
	struct Cell c = { fb, px, py, cx, cy, cells, cols, rows, cells[cy * cols + cx] };

	switch (cell_role(&c)) {
	case TR_TITLE:
		draw_title(&c);
		break;
	case TR_FRAME:
		draw_frame(&c);
		break;
	case TR_MENUBAR:
		draw_menubar(&c);
		break;
	case TR_BUTTON:
		draw_button(&c);
		break;
	case TR_DROP:
		draw_drop(&c);
		break;
	case TR_ICON:
		draw_icon(&c);
		break;
	case TR_LABEL:
		draw_label(&c);
		break;
	default:
		break;
	}
}

void theme_shadow(struct gfx_canvas *fb, int px, int py, unsigned int bits)
{
	static const int depth = 7;
	int i, j;

	for (j = 0; j < CH; j++) {
		for (i = 0; i < CW; i++) {
			unsigned int a = 0, b = 0;

			if ((bits & TR_SHADOW_R) && (bits & TR_SHADOW_B)) {
				/* the corner: fades with the distance from the window */
				if (i < depth && j < depth)
					a = (unsigned int)(depth - (i > j ? i : j)) * 11;
			} else if (bits & TR_SHADOW_R) {
				if (i < depth)
					a = (unsigned int)(depth - i) * 11;
			} else if (j < depth) {
				b = (unsigned int)(depth - j) * 11;
			}
			if (a < b)
				a = b;
			if (a)
				gfx_plot(fb, px + i, py + j, rgb(0, 0, 0), a);
		}
	}
}

int theme_icon_id(const char *name)
{
	int i;

	for (i = 1; i < ICON_COUNT; i++)
		if (!strcmp(theme_icon_names[i], name))
			return i;
	return 0;
}
