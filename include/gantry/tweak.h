/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _GANTRY_TWEAK_H
#define _GANTRY_TWEAK_H

#include <gantry/kit.h>

typedef struct gantry_tweak gantry_tweak;
typedef struct gantry_tweak_factory gantry_tweak_factory;
typedef int (*gantry_tweak_enable_fn)(gantry_tweak *);
typedef void (*gantry_tweak_disable_fn)(gantry_tweak *);
typedef gantry_tweak *(*gantry_tweak_make_fn)(void);

struct gantry_tweak {
	gantry_node node;
	gantry_tweak_enable_fn enable;
	gantry_tweak_disable_fn disable;
	bool on;
	bool default_on;
};

struct gantry_tweak_factory {
	const char *name;
	gantry_tweak_make_fn make;
	gantry_tweak_factory *next;
};

gantry_tweak *gantry_tweak_create(const char *name, const char *info, bool default_on,
	gantry_tweak_enable_fn enable, gantry_tweak_disable_fn disable);
void gantry_tweak_register(gantry_tweak_factory *factory);
void gantry_tweaks_init(void);
int gantry_tweak_set_state(gantry_tweak *tweak, bool on);
bool gantry_tweak_enabled(const gantry_tweak *tweak);
int gantry_tweaks_boot(gantry_node *root);
gantry_tweak *gantry_tweak_find(const char *name);
int gantry_tweak_set_named(const char *name, bool on);
int gantry_tweaks_count(void);
int gantry_tweaks_format(char *buf, size_t size);
void gantry_tweaks_reset(void);

#define KIT_TWEAK_NTH 0
#define KIT_TWEAK_SET 1

HIX_BEGIN_C
int gantry_tweak_set(const char *name, int on);
int gantry_tweak_format(char *buf, size_t size);
HIX_END_C

#endif
