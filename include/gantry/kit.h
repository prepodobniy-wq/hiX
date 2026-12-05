/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _GANTRY_KIT_H
#define _GANTRY_KIT_H

#include <gantry/gantry.h>
#include <hix/kitabi.h>

typedef struct gantry_service gantry_service;
typedef struct gantry_service_table gantry_service_table;
typedef void (*gantry_notify_fn)(const char *topic, long arg, void *ctx);
typedef long (*gantry_service_call_fn)(gantry_service *, u32, struct kit_msg *);

struct gantry_service {
	gantry_node node;
	gantry_service_call_fn call;
};

#define GANTRY_SERVICES_MAX 16
#define GANTRY_NOTIFY_MAX_SUBS 16
#define GANTRY_NOTIFY_MAX_TOPICS 24
#define GANTRY_PROPERTIES_MAX 48
#define GANTRY_PROPERTIES_KEY 24
#define GANTRY_PROPERTIES_VAL 64

int gantry_service_publish(gantry_service *service);
int gantry_service_lookup_handle(const char *name);
long gantry_service_call_handle(int handle, u32 op, struct kit_msg *msg);
int gantry_service_count(void);
void gantry_services_reset(void);
int gantry_notify_subscribe(const char *topic, gantry_notify_fn fn, void *ctx);
int gantry_notify_unsubscribe(int id);
int gantry_notify_post(const char *topic, long arg);
unsigned gantry_notify_posted(const char *topic);
void gantry_notify_reset(void);
int gantry_property_set(const char *key, const char *val);
const char *gantry_property_get(const char *key);
bool gantry_property_nth(int i, const char **key, const char **val);
int gantry_property_count(void);
void gantry_property_reset(void);
void gantry_kits_init(gantry_node *root);

HIX_BEGIN_C
int gantry_post(const char *topic, long arg);
int gantry_prop_set(const char *key, const char *val);
long gantry_service_lookup(const char *name);
long gantry_service_call(int handle, unsigned int op, struct kit_msg *m);
HIX_END_C

#endif
