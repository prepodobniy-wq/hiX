/* SPDX-License-Identifier: GPL-2.0-only */
#include <hix/kernel.h>
#include <hix/errno.h>
#include <aether/kalloc.h>
#include <gantry/tweak.h>

struct procwatch { gantry_tweak tweak; int spawn; int exit; };
struct procstats { gantry_tweak tweak; int spawn; int exit; unsigned spawned; unsigned exited; };

static void procwatch_event(const char *topic, long arg, void *ctx)
{
	(void)ctx;
	pr_info("procwatch: %s pid %ld\n", topic, arg);
}
static int procwatch_enable(gantry_tweak *base)
{
	struct procwatch *t = (struct procwatch *)base;
	t->spawn = gantry_notify_subscribe("proc.spawn", procwatch_event, t);
	t->exit = gantry_notify_subscribe("proc.exit", procwatch_event, t);
	if (t->spawn < 0 || t->exit < 0) {
		if (t->spawn >= 0) gantry_notify_unsubscribe(t->spawn);
		if (t->exit >= 0) gantry_notify_unsubscribe(t->exit);
		t->spawn = t->exit = -1;
		return -ENOSPC;
	}
	return 0;
}
static void procwatch_disable(gantry_tweak *base)
{
	struct procwatch *t = (struct procwatch *)base;
	if (t->spawn >= 0) gantry_notify_unsubscribe(t->spawn);
	if (t->exit >= 0) gantry_notify_unsubscribe(t->exit);
	t->spawn = t->exit = -1;
}
static gantry_tweak *make_procwatch(void)
{
	struct procwatch *t = kzalloc(sizeof(*t));
	gantry_tweak *base;
	if (!t) return NULL;
	base = gantry_tweak_create("procwatch", "log process start/exit to dmesg", false,
		procwatch_enable, procwatch_disable);
	if (!base) { kfree(t); return NULL; }
	t->tweak = *base;
	kfree(base);
	t->spawn = t->exit = -1;
	return &t->tweak;
}

static void procstats_publish(struct procstats *t)
{
	char value[12];
	snprintf(value, sizeof(value), "%u", t->spawned);
	gantry_property_set("sys.spawned", value);
	snprintf(value, sizeof(value), "%u", t->exited);
	gantry_property_set("sys.exited", value);
}
static void procstats_event(const char *topic, long arg, void *ctx)
{
	struct procstats *t = (struct procstats *)ctx;
	(void)arg;
	if (!strcmp(topic, "proc.spawn")) t->spawned++;
	else t->exited++;
	procstats_publish(t);
}
static int procstats_enable(gantry_tweak *base)
{
	struct procstats *t = (struct procstats *)base;
	t->spawn = gantry_notify_subscribe("proc.spawn", procstats_event, t);
	t->exit = gantry_notify_subscribe("proc.exit", procstats_event, t);
	procstats_publish(t);
	return t->spawn < 0 || t->exit < 0 ? -ENOSPC : 0;
}
static void procstats_disable(gantry_tweak *base)
{
	struct procstats *t = (struct procstats *)base;
	if (t->spawn >= 0) gantry_notify_unsubscribe(t->spawn);
	if (t->exit >= 0) gantry_notify_unsubscribe(t->exit);
	t->spawn = t->exit = -1;
}
static gantry_tweak *make_procstats(void)
{
	struct procstats *t = kzalloc(sizeof(*t));
	gantry_tweak *base;
	if (!t) return NULL;
	base = gantry_tweak_create("procstats", "sys.spawned / sys.exited properties", true,
		procstats_enable, procstats_disable);
	if (!base) { kfree(t); return NULL; }
	t->tweak = *base;
	kfree(base);
	t->spawn = t->exit = -1;
	return &t->tweak;
}

static gantry_tweak_factory procwatch_factory = { "procwatch", make_procwatch, NULL };
static gantry_tweak_factory procstats_factory = { "procstats", make_procstats, NULL };
static int tweaks_registered;

void gantry_tweaks_init(void)
{
	if (tweaks_registered) return;
	gantry_tweak_register(&procwatch_factory);
	gantry_tweak_register(&procstats_factory);
	tweaks_registered = 1;
}
