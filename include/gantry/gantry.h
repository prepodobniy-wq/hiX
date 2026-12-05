/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _GANTRY_GANTRY_H
#define _GANTRY_GANTRY_H

#include <hix/types.h>
#include <hix/linkage.h>

#define GANTRY_NODE_MAX_PROPS 8
#define GANTRY_NODE_KEY_LEN 16
#define GANTRY_NODE_VAL_LEN 40
#define GANTRY_NODE_NAME_LEN 24

typedef struct gantry_node gantry_node;
typedef struct gantry_driver gantry_driver;
typedef struct gantry_driver_factory gantry_driver_factory;

typedef int (*gantry_driver_probe_fn)(gantry_driver *, gantry_node *);
typedef int (*gantry_driver_start_fn)(gantry_driver *, gantry_node *);
typedef void (*gantry_driver_stop_fn)(gantry_driver *);
typedef gantry_driver *(*gantry_driver_make_fn)(void);

struct gantry_node_prop {
	char key[GANTRY_NODE_KEY_LEN];
	char val[GANTRY_NODE_VAL_LEN];
};

struct gantry_node {
	int refs;
	char name[GANTRY_NODE_NAME_LEN];
	char cls[GANTRY_NODE_NAME_LEN];
	struct gantry_node_prop props[GANTRY_NODE_MAX_PROPS];
	int nprops;
	gantry_node *parent;
	gantry_node *child;
	gantry_node *next;
};

struct gantry_driver {
	gantry_node node;
	gantry_driver_probe_fn probe;
	gantry_driver_start_fn start;
	gantry_driver_stop_fn stop;
};

struct gantry_driver_factory {
	const char *name;
	const char *provider_class;
	gantry_driver_make_fn make;
	gantry_driver_factory *next;
};

gantry_node *gantry_node_create(const char *cls, const char *name);
void gantry_node_retain(gantry_node *node);
void gantry_node_release(gantry_node *node);
void gantry_node_attach(gantry_node *parent, gantry_node *node);
void gantry_node_set(gantry_node *node, const char *key, const char *val);
void gantry_node_set_hex(gantry_node *node, const char *key, u32 val);
const char *gantry_node_get(const gantry_node *node, const char *key);
u32 gantry_node_get_hex(const gantry_node *node, const char *key, u32 dflt);
unsigned gantry_node_tree_count(const gantry_node *node);
gantry_node *gantry_node_find(gantry_node *node, const char *name);
gantry_node *gantry_node_find_class(gantry_node *node, const char *cls);
gantry_node *gantry_node_driver(const gantry_node *node);

static inline const char *gantry_node_name(const gantry_node *n) { return n->name; }
static inline const char *gantry_node_class(const gantry_node *n) { return n->cls; }
static inline gantry_node *gantry_node_parent(const gantry_node *n) { return n->parent; }
static inline gantry_node *gantry_node_child(const gantry_node *n) { return n->child; }
static inline gantry_node *gantry_node_next(const gantry_node *n) { return n->next; }
static inline int gantry_node_prop_count(const gantry_node *n) { return n->nprops; }
static inline const char *gantry_node_prop_key(const gantry_node *n, int i)
{ return n->props[i].key; }
static inline const char *gantry_node_prop_val(const gantry_node *n, int i)
{ return n->props[i].val; }

gantry_driver *gantry_driver_create(const char *name, gantry_driver_probe_fn probe,
	gantry_driver_start_fn start, gantry_driver_stop_fn stop);
void gantry_driver_register(gantry_driver_factory *factory);
int gantry_driver_factory_count(void);
void gantry_drivers_init(void);

gantry_node *gantry_registry_root(void);
void gantry_registry_reset(void);
int gantry_registry_match(gantry_node *node);
int gantry_registry_format(const gantry_node *node, char *buf, size_t size);
void gantry_add_pci_device(gantry_node *bus, int dev, int fn, u32 id, u32 class_rev,
	u32 bar0, u32 bar1);

HIX_BEGIN_C
void gantry_boot(void);
int gantry_format(char *buf, size_t size);
unsigned gantry_node_count(void);
HIX_END_C

#endif
