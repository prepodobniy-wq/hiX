/* SPDX-License-Identifier: GPL-2.0-only */
#include <hix/kernel.h>
#include <hix/errno.h>
#include <hix/version.h>
#include <aether/kalloc.h>
#include <gantry/kit.h>

static gantry_service *services[GANTRY_SERVICES_MAX];
static gantry_node *service_node;

static int service_lookup(const char *name)
{
	int i;
	for (i = 0; i < GANTRY_SERVICES_MAX; i++)
		if (services[i] && !strcmp(services[i]->node.name, name))
			return i;
	return -ENOENT;
}

int gantry_service_publish(gantry_service *service)
{
	int i;
	if (!service || service_lookup(service->node.name) >= 0)
		return -EEXIST;
	for (i = 0; i < GANTRY_SERVICES_MAX; i++) {
		if (services[i])
			continue;
		services[i] = service;
		if (!service_node)
			service_node = gantry_node_find(gantry_registry_root(), "Services");
		if (service_node)
			gantry_node_attach(service_node, &service->node);
		gantry_node_set_hex(&service->node, "handle", (u32)i);
		return i;
	}
	return -ENOSPC;
}

int gantry_service_lookup_handle(const char *name)
{
	return service_lookup(name);
}

long gantry_service_call_handle(int handle, u32 op, struct kit_msg *msg)
{
	if (handle < 0 || handle >= GANTRY_SERVICES_MAX || !services[handle])
		return -ENOENT;
	if (!msg || msg->len > KIT_DATA_MAX)
		return -EINVAL;
	msg->data[KIT_DATA_MAX - 1] = '\0';
	return services[handle]->call ? services[handle]->call(services[handle], op, msg) : -ENOSYS;
}

int gantry_service_count(void)
{
	int i, n = 0;
	for (i = 0; i < GANTRY_SERVICES_MAX; i++)
		if (services[i])
			n++;
	return n;
}

void gantry_services_reset(void)
{
	memset(services, 0, sizeof(services));
	service_node = NULL;
}

struct gantry_subscription {
	char topic[24];
	gantry_notify_fn fn;
	void *ctx;
	bool used;
};
struct gantry_topic {
	char name[24];
	unsigned count;
};
static struct gantry_subscription subscriptions[GANTRY_NOTIFY_MAX_SUBS];
static struct gantry_topic topics[GANTRY_NOTIFY_MAX_TOPICS];

int gantry_notify_subscribe(const char *topic, gantry_notify_fn fn, void *ctx)
{
	int i;
	if (!fn || !topic)
		return -EINVAL;
	for (i = 0; i < GANTRY_NOTIFY_MAX_SUBS; i++) {
		if (subscriptions[i].used)
			continue;
		strlcpy(subscriptions[i].topic, topic, sizeof(subscriptions[i].topic));
		subscriptions[i].fn = fn;
		subscriptions[i].ctx = ctx;
		subscriptions[i].used = true;
		return i;
	}
	return -ENOSPC;
}

int gantry_notify_unsubscribe(int id)
{
	if (id < 0 || id >= GANTRY_NOTIFY_MAX_SUBS || !subscriptions[id].used)
		return -ENOENT;
	subscriptions[id].used = false;
	return 0;
}

int gantry_notify_post(const char *topic, long arg)
{
	struct gantry_subscription local[GANTRY_NOTIFY_MAX_SUBS];
	int i, n = 0, called = 0;
	struct gantry_topic *found = NULL;
	if (!topic)
		return -EINVAL;
	for (i = 0; i < GANTRY_NOTIFY_MAX_TOPICS; i++)
		if (topics[i].name[0] && !strcmp(topics[i].name, topic)) {
			found = &topics[i];
			break;
		}
	if (!found)
		for (i = 0; i < GANTRY_NOTIFY_MAX_TOPICS; i++)
			if (!topics[i].name[0]) {
				found = &topics[i];
				strlcpy(found->name, topic, sizeof(found->name));
				break;
			}
	if (found)
		found->count++;
	for (i = 0; i < GANTRY_NOTIFY_MAX_SUBS; i++)
		if (subscriptions[i].used &&
			(!strcmp(subscriptions[i].topic, topic) || !strcmp(subscriptions[i].topic, "*")))
			local[n++] = subscriptions[i];
	for (i = 0; i < n; i++) {
		local[i].fn(topic, arg, local[i].ctx);
		called++;
	}
	return called;
}

unsigned gantry_notify_posted(const char *topic)
{
	int i;
	for (i = 0; i < GANTRY_NOTIFY_MAX_TOPICS; i++)
		if (topics[i].name[0] && !strcmp(topics[i].name, topic))
			return topics[i].count;
	return 0;
}

void gantry_notify_reset(void)
{
	memset(subscriptions, 0, sizeof(subscriptions));
	memset(topics, 0, sizeof(topics));
}

struct gantry_property {
	char key[GANTRY_PROPERTIES_KEY];
	char val[GANTRY_PROPERTIES_VAL];
};
static struct gantry_property properties[GANTRY_PROPERTIES_MAX];
static int nproperties;

int gantry_property_set(const char *key, const char *val)
{
	int i;
	if (!key || !val || !key[0] || strlen(key) >= GANTRY_PROPERTIES_KEY ||
		strlen(val) >= GANTRY_PROPERTIES_VAL)
		return -EINVAL;
	for (i = 0; i < nproperties; i++)
		if (!strcmp(properties[i].key, key))
			break;
	if (i == nproperties) {
		if (nproperties == GANTRY_PROPERTIES_MAX)
			return -ENOSPC;
		strlcpy(properties[i].key, key, sizeof(properties[i].key));
		nproperties++;
	}
	strlcpy(properties[i].val, val, sizeof(properties[i].val));
	return 0;
}

const char *gantry_property_get(const char *key)
{
	int i;
	for (i = 0; i < nproperties; i++)
		if (!strcmp(properties[i].key, key))
			return properties[i].val;
	return NULL;
}

bool gantry_property_nth(int i, const char **key, const char **val)
{
	if (i < 0 || i >= nproperties)
		return false;
	*key = properties[i].key;
	*val = properties[i].val;
	return true;
}
int gantry_property_count(void) { return nproperties; }
void gantry_property_reset(void) { nproperties = 0; memset(properties, 0, sizeof(properties)); }

static long prop_call(gantry_service *service, u32 op, struct kit_msg *m)
{
	const char *value, *key;
	char *eq;
	(void)service;
	switch (op) {
	case KIT_PROP_GET:
		value = gantry_property_get(m->data);
		if (!value) return -ENOENT;
		m->len = (unsigned)strlen(value) + 1;
		strlcpy(m->data, value, KIT_DATA_MAX);
		return (long)m->len;
	case KIT_PROP_SET:
		eq = strchr(m->data, '=');
		if (!eq) return -EINVAL;
		*eq = '\0';
		if (strncmp(m->data, "user.", 5)) return -EACCES;
		return gantry_property_set(m->data, eq + 1);
	case KIT_PROP_NTH:
		if (!gantry_property_nth((int)m->len, &key, &value)) return -ENOENT;
		m->len = (unsigned)snprintf(m->data, KIT_DATA_MAX, "%s=%s", key, value) + 1;
		return (long)m->len;
	default: return -ENOSYS;
	}
}

static long system_call(gantry_service *service, u32 op, struct kit_msg *m)
{
	u32 ticks;
	(void)service;
	switch (op) {
	case KIT_SYS_INFO:
		m->len = (unsigned)snprintf(m->data, KIT_DATA_MAX, "%s %s (%s, %s, %s, %s)",
			HIX_NAME, HIX_RELEASE, AETHER_NAME, QUBIX_NAME, STEEL_NAME, GANTRY_NAME) + 1;
		return (long)m->len;
	case KIT_SYS_TICKS:
		ticks = (u32)jiffies;
		memcpy(m->data, &ticks, sizeof(ticks)); m->len = sizeof(ticks); return 0;
	case KIT_SYS_NODES:
		m->len = (unsigned)snprintf(m->data, KIT_DATA_MAX, "%u",
			gantry_node_tree_count(gantry_registry_root())) + 1;
		return (long)m->len;
	default: return -ENOSYS;
	}
}

static long notify_call(gantry_service *service, u32 op, struct kit_msg *m)
{
	(void)service;
	switch (op) {
	case KIT_NOTIFY_POST:
		if (strncmp(m->data, "user.", 5)) return -EACCES;
		return gantry_notify_post(m->data, 0);
	case KIT_NOTIFY_COUNT: return (long)gantry_notify_posted(m->data);
	default: return -ENOSYS;
	}
}

static gantry_service *system_service, *prop_service, *notify_service;

void gantry_kits_init(gantry_node *root)
{
	gantry_node *table = gantry_node_create("ServiceTable", "Services");
	(void)root;
	if (!table) return;
	gantry_node_attach(root, table);
	service_node = table;
	system_service = kzalloc(sizeof(*system_service));
	prop_service = kzalloc(sizeof(*prop_service));
	notify_service = kzalloc(sizeof(*notify_service));
	if (!system_service || !prop_service || !notify_service)
		return;
	system_service->node.refs = 1;
	strlcpy(system_service->node.cls, "Service", sizeof(system_service->node.cls));
	strlcpy(system_service->node.name, "kit.system", sizeof(system_service->node.name));
	system_service->call = system_call;
	prop_service->node.refs = 1;
	strlcpy(prop_service->node.cls, "Service", sizeof(prop_service->node.cls));
	strlcpy(prop_service->node.name, "kit.prop", sizeof(prop_service->node.name));
	prop_service->call = prop_call;
	notify_service->node.refs = 1;
	strlcpy(notify_service->node.cls, "Service", sizeof(notify_service->node.cls));
	strlcpy(notify_service->node.name, "kit.notify", sizeof(notify_service->node.name));
	notify_service->call = notify_call;
	gantry_service_publish(system_service);
	gantry_service_publish(prop_service);
	gantry_service_publish(notify_service);
	gantry_property_set("hix.release", HIX_RELEASE);
	gantry_property_set("hix.platform", GANTRY_NAME);
	gantry_notify_post("gantry.kits", gantry_service_count());
}

int gantry_post(const char *topic, long arg) { return gantry_notify_post(topic, arg); }
int gantry_prop_set(const char *key, const char *val) { return gantry_property_set(key, val); }
long gantry_service_lookup(const char *name) { return service_lookup(name); }
long gantry_service_call(int handle, unsigned int op, struct kit_msg *m)
{
	return gantry_service_call_handle(handle, op, m);
}
