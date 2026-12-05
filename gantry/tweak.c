/* SPDX-License-Identifier: GPL-2.0-only */
#include <hix/kernel.h>
#include <hix/errno.h>
#include <aether/kalloc.h>
#include <gantry/tweak.h>

static gantry_tweak_factory *tweak_factories;
static gantry_tweak *tweaks[16];
static int ntweaks;

void gantry_tweak_register(gantry_tweak_factory *factory)
{
	if (!factory) return;
	factory->next = tweak_factories;
	tweak_factories = factory;
}

gantry_tweak *gantry_tweak_create(const char *name, const char *info, bool default_on,
	gantry_tweak_enable_fn enable, gantry_tweak_disable_fn disable)
{
	gantry_tweak *tweak = kzalloc(sizeof(*tweak));
	if (!tweak) return NULL;
	tweak->node.refs = 1;
	strlcpy(tweak->node.cls, "Tweak", sizeof(tweak->node.cls));
	strlcpy(tweak->node.name, name, sizeof(tweak->node.name));
	tweak->enable = enable;
	tweak->disable = disable;
	tweak->default_on = default_on;
	gantry_node_set(&tweak->node, "state", "off");
	gantry_node_set(&tweak->node, "info", info);
	return tweak;
}

int gantry_tweak_set_state(gantry_tweak *tweak, bool on)
{
	int ret;
	if (!tweak || on == tweak->on) return 0;
	if (on) {
		ret = tweak->enable ? tweak->enable(tweak) : 0;
		if (ret) return ret;
	} else if (tweak->disable) {
		tweak->disable(tweak);
	}
	tweak->on = on;
	gantry_node_set(&tweak->node, "state", on ? "on" : "off");
	gantry_notify_post(on ? "tweak.on" : "tweak.off", 0);
	return 0;
}

bool gantry_tweak_enabled(const gantry_tweak *tweak) { return tweak && tweak->on; }

static long tweak_call(gantry_service *service, u32 op, struct kit_msg *m)
{
	unsigned i;
	char *eq;
	(void)service;
	switch (op) {
	case KIT_TWEAK_NTH:
		i = m->len;
		if (i >= (unsigned)ntweaks) return -ENOENT;
		m->len = (unsigned)snprintf(m->data, KIT_DATA_MAX, "%s %s %s",
			tweaks[i]->node.name, gantry_node_get(&tweaks[i]->node, "state"),
			gantry_node_get(&tweaks[i]->node, "info")) + 1;
		return (long)m->len;
	case KIT_TWEAK_SET:
		eq = strchr(m->data, '=');
		if (!eq) return -EINVAL;
		*eq = '\0';
		if (!strcmp(eq + 1, "on")) return gantry_tweak_set_named(m->data, true);
		if (!strcmp(eq + 1, "off")) return gantry_tweak_set_named(m->data, false);
		return -EINVAL;
	default: return -ENOSYS;
	}
}

int gantry_tweaks_boot(gantry_node *root)
{
	gantry_tweak_factory *factory;
	gantry_tweak *tweak;
	gantry_node *table = gantry_node_create("TweakTable", "Tweaks");
	gantry_service *service;
	int started = 0;
	if (!table) return 0;
	gantry_node_attach(root, table);
	for (factory = tweak_factories; factory && ntweaks < 16; factory = factory->next) {
		tweak = factory->make();
		if (!tweak) continue;
		gantry_node_attach(table, &tweak->node);
		tweaks[ntweaks++] = tweak;
	}
	service = kzalloc(sizeof(*service));
	if (service) {
		service->node.refs = 1;
		strlcpy(service->node.cls, "Service", sizeof(service->node.cls));
		strlcpy(service->node.name, "kit.tweak", sizeof(service->node.name));
		service->call = tweak_call;
		gantry_service_publish(service);
	}
	for (int i = 0; i < ntweaks; i++)
		if (tweaks[i]->default_on && gantry_tweak_set_state(tweaks[i], true) == 0)
			started++;
	return started;
}

gantry_tweak *gantry_tweak_find(const char *name)
{
	int i;
	for (i = 0; i < ntweaks; i++)
		if (!strcmp(tweaks[i]->node.name, name)) return tweaks[i];
	return NULL;
}
int gantry_tweak_set_named(const char *name, bool on)
{
	gantry_tweak *tweak = gantry_tweak_find(name);
	return tweak ? gantry_tweak_set_state(tweak, on) : -ENOENT;
}
int gantry_tweaks_count(void) { return ntweaks; }

int gantry_tweaks_format(char *buf, size_t size)
{
	int i, len = 0;
	if (!buf || !size) return 0;
	for (i = 0; i < ntweaks && (size_t)len < size; i++)
		len += snprintf(buf + len, size - (size_t)len, "%-12s %-3s %s\n",
			tweaks[i]->node.name, gantry_node_get(&tweaks[i]->node, "state"),
			gantry_node_get(&tweaks[i]->node, "info"));
	return (size_t)len < size ? len : (int)size - 1;
}
void gantry_tweaks_reset(void)
{
	int i;
	for (i = 0; i < ntweaks; i++) tweaks[i] = NULL;
	ntweaks = 0;
}

int gantry_tweak_set(const char *name, int on) { return gantry_tweak_set_named(name, on != 0); }
int gantry_tweak_format(char *buf, size_t size) { return gantry_tweaks_format(buf, size); }
