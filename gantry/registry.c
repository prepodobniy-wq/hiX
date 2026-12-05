/* SPDX-License-Identifier: GPL-2.0-only */
#include <hix/kernel.h>
#include <aether/kalloc.h>
#include <gantry/gantry.h>

static gantry_node *registry_root;
static gantry_driver_factory *factories;

static void copy_text(char *dst, const char *src, size_t cap)
{
	strlcpy(dst, src ? src : "", cap);
}

gantry_node *gantry_node_create(const char *cls, const char *name)
{
	gantry_node *node = kzalloc(sizeof(*node));
	if (!node)
		return NULL;
	node->refs = 1;
	copy_text(node->cls, cls, sizeof(node->cls));
	copy_text(node->name, name, sizeof(node->name));
	return node;
}

void gantry_node_retain(gantry_node *node)
{
	if (node)
		node->refs++;
}

void gantry_node_release(gantry_node *node)
{
	gantry_node *child, *next;
	if (!node)
		return;
	if (--node->refs != 0)
		return;
	child = node->child;
	while (child) {
		next = child->next;
		gantry_node_release(child);
		child = next;
	}
	kfree(node);
}

void gantry_node_attach(gantry_node *parent, gantry_node *node)
{
	gantry_node **link;
	if (!parent || !node)
		return;
	node->parent = parent;
	node->next = NULL;
	link = &parent->child;
	while (*link)
		link = &(*link)->next;
	*link = node;
}

void gantry_node_set(gantry_node *node, const char *key, const char *val)
{
	int i;
	if (!node || !key)
		return;
	for (i = 0; i < node->nprops; i++) {
		if (!strcmp(node->props[i].key, key)) {
			copy_text(node->props[i].val, val, sizeof(node->props[i].val));
			return;
		}
	}
	if (node->nprops == GANTRY_NODE_MAX_PROPS)
		return;
	copy_text(node->props[node->nprops].key, key, sizeof(node->props[0].key));
	copy_text(node->props[node->nprops].val, val, sizeof(node->props[0].val));
	node->nprops++;
}

void gantry_node_set_hex(gantry_node *node, const char *key, u32 val)
{
	char buf[12];
	snprintf(buf, sizeof(buf), "%x", val);
	gantry_node_set(node, key, buf);
}

const char *gantry_node_get(const gantry_node *node, const char *key)
{
	int i;
	if (!node || !key)
		return NULL;
	for (i = 0; i < node->nprops; i++)
		if (!strcmp(node->props[i].key, key))
			return node->props[i].val;
	return NULL;
}

u32 gantry_node_get_hex(const gantry_node *node, const char *key, u32 dflt)
{
	const char *s = gantry_node_get(node, key);
	u32 value = 0;
	if (!s || !*s)
		return dflt;
	for (; *s; s++) {
		if (*s >= '0' && *s <= '9')
			value = value * 16 + (u32)(*s - '0');
		else if (*s >= 'a' && *s <= 'f')
			value = value * 16 + (u32)(*s - 'a' + 10);
		else if (*s >= 'A' && *s <= 'F')
			value = value * 16 + (u32)(*s - 'A' + 10);
		else
			return dflt;
	}
	return value;
}

unsigned gantry_node_tree_count(const gantry_node *node)
{
	unsigned count = 1;
	const gantry_node *child;
	if (!node)
		return 0;
	for (child = node->child; child; child = child->next)
		count += gantry_node_tree_count(child);
	return count;
}

gantry_node *gantry_node_find(gantry_node *node, const char *name)
{
	gantry_node *child, *found;
	if (!node || !name)
		return NULL;
	if (!strcmp(node->name, name))
		return node;
	for (child = node->child; child; child = child->next) {
		found = gantry_node_find(child, name);
		if (found)
			return found;
	}
	return NULL;
}

gantry_node *gantry_node_find_class(gantry_node *node, const char *cls)
{
	gantry_node *child, *found;
	if (!node || !cls)
		return NULL;
	if (!strcmp(node->cls, cls))
		return node;
	for (child = node->child; child; child = child->next) {
		found = gantry_node_find_class(child, cls);
		if (found)
			return found;
	}
	return NULL;
}

gantry_node *gantry_node_driver(const gantry_node *node)
{
	gantry_node *child;
	if (!node)
		return NULL;
	for (child = node->child; child; child = child->next)
		if (!strcmp(child->cls, "Driver"))
			return child;
	return NULL;
}

gantry_driver *gantry_driver_create(const char *name, gantry_driver_probe_fn probe,
	gantry_driver_start_fn start, gantry_driver_stop_fn stop)
{
	gantry_driver *driver = kzalloc(sizeof(*driver));
	if (!driver)
		return NULL;
	driver->node.refs = 1;
	copy_text(driver->node.cls, "Driver", sizeof(driver->node.cls));
	copy_text(driver->node.name, name, sizeof(driver->node.name));
	driver->probe = probe;
	driver->start = start;
	driver->stop = stop;
	return driver;
}

void gantry_driver_register(gantry_driver_factory *factory)
{
	if (!factory)
		return;
	factory->next = factories;
	factories = factory;
}

int gantry_driver_factory_count(void)
{
	int count = 0;
	gantry_driver_factory *f;
	for (f = factories; f; f = f->next)
		count++;
	return count;
}

gantry_node *gantry_registry_root(void)
{
	if (!registry_root)
		registry_root = gantry_node_create("Platform", "Root");
	return registry_root;
}

void gantry_registry_reset(void)
{
	gantry_node_release(registry_root);
	registry_root = NULL;
}

int gantry_registry_match(gantry_node *node)
{
	gantry_driver *best = NULL, *driver;
	gantry_driver_factory *factory;
	gantry_node *child;
	int best_score = -1, score, started = 0;
	if (!node)
		return 0;
	if (strcmp(node->cls, "Driver") && !gantry_node_driver(node)) {
		for (factory = factories; factory; factory = factory->next) {
			if (strcmp(factory->provider_class, node->cls))
				continue;
			driver = factory->make();
			if (!driver)
				continue;
			score = driver->probe ? driver->probe(driver, node) : -1;
			if (score > best_score) {
				if (best)
					gantry_node_release(&best->node);
				best = driver;
				best_score = score;
			} else {
				gantry_node_release(&driver->node);
			}
		}
		if (best) {
			if (best->start && best->start(best, node) == 0) {
				gantry_node_set_hex(&best->node, "score", (u32)best_score);
				gantry_node_attach(node, &best->node);
				started++;
			} else {
				gantry_node_release(&best->node);
			}
		}
	}
	for (child = node->child; child; child = child->next)
		if (strcmp(child->cls, "Driver"))
			started += gantry_registry_match(child);
	return started;
}

static int dump_node(const gantry_node *node, int depth, char *buf, size_t size, int len)
{
	int i;
	const gantry_node *child;
	if ((size_t)len >= size)
		return len;
	len += snprintf(buf + len, size - (size_t)len, "%*s+-o %s  <%s", depth * 2, "",
		node->name, node->cls);
	for (i = 0; i < node->nprops && (size_t)len < size; i++)
		len += snprintf(buf + len, size - (size_t)len, " %s=%s",
			node->props[i].key, node->props[i].val);
	if ((size_t)len < size)
		len += snprintf(buf + len, size - (size_t)len, ">\n");
	for (child = node->child; child; child = child->next)
		len = dump_node(child, depth + 1, buf, size, len);
	return len;
}

int gantry_registry_format(const gantry_node *node, char *buf, size_t size)
{
	int len;
	if (!buf || !size || !node)
		return 0;
	len = dump_node(node, 0, buf, size, 0);
	return (size_t)len < size ? len : (int)size - 1;
}

void gantry_add_pci_device(gantry_node *bus, int dev, int fn, u32 id, u32 class_rev,
	u32 bar0, u32 bar1)
{
	char name[GANTRY_NODE_NAME_LEN];
	gantry_node *node;
	snprintf(name, sizeof(name), "%02x.%d", dev, fn);
	node = gantry_node_create("PCIDevice", name);
	if (!node)
		return;
	gantry_node_set_hex(node, "vendor", id & 0xffff);
	gantry_node_set_hex(node, "device", id >> 16);
	gantry_node_set_hex(node, "class", class_rev >> 16);
	gantry_node_set_hex(node, "bar0", bar0);
	gantry_node_set_hex(node, "bar1", bar1);
	gantry_node_attach(bus, node);
}
