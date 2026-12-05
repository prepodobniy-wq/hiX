/* SPDX-License-Identifier: GPL-2.0-only */
#include <gantry/gantry.h>

static int generic_probe(gantry_driver *driver, gantry_node *provider)
{
	(void)driver; (void)provider;
	return 10;
}

static int generic_start(gantry_driver *driver, gantry_node *provider)
{
	const char *kind;
	switch (gantry_node_get_hex(provider, "class", 0) >> 8) {
	case 0x01: kind = "storage"; break;
	case 0x02: kind = "network"; break;
	case 0x03: kind = "display"; break;
	case 0x04: kind = "multimedia"; break;
	case 0x05: kind = "memory"; break;
	case 0x06: kind = "bridge"; break;
	case 0x0c: kind = "serial-bus"; break;
	default: kind = "other"; break;
	}
	gantry_node_set(&driver->node, "kind", kind);
	return 0;
}

static int bochs_probe(gantry_driver *driver, gantry_node *provider)
{
	(void)driver;
	return gantry_node_get_hex(provider, "vendor", 0) == 0x1234 &&
		gantry_node_get_hex(provider, "device", 0) == 0x1111 ? 100 : -1;
}

static int bochs_start(gantry_driver *driver, gantry_node *provider)
{
	gantry_node_set(&driver->node, "kind", "display");
	gantry_node_set(&driver->node, "mode", "1024x768x32");
	gantry_node_set_hex(&driver->node, "fb", gantry_node_get_hex(provider, "bar0", 0) & ~0xfU);
	return 0;
}

static int vmware_probe(gantry_driver *driver, gantry_node *provider)
{
	(void)driver;
	return gantry_node_get_hex(provider, "vendor", 0) == 0x15ad &&
		gantry_node_get_hex(provider, "device", 0) == 0x0405 ? 100 : -1;
}

static int vmware_start(gantry_driver *driver, gantry_node *provider)
{
	gantry_node_set(&driver->node, "kind", "display");
	gantry_node_set(&driver->node, "mode", "1024x768x32");
	gantry_node_set_hex(&driver->node, "fb", gantry_node_get_hex(provider, "bar1", 0) & ~0xfU);
	return 0;
}

static gantry_driver *make_generic(void)
{
	return gantry_driver_create("GenericPCI", generic_probe, generic_start, NULL);
}
static gantry_driver *make_bochs(void)
{
	return gantry_driver_create("BochsDisplay", bochs_probe, bochs_start, NULL);
}
static gantry_driver *make_vmware(void)
{
	return gantry_driver_create("VMwareDisplay", vmware_probe, vmware_start, NULL);
}

static gantry_driver_factory generic_factory = { "GenericPCI", "PCIDevice", make_generic, NULL };
static gantry_driver_factory bochs_factory = { "BochsDisplay", "PCIDevice", make_bochs, NULL };
static gantry_driver_factory vmware_factory = { "VMwareDisplay", "PCIDevice", make_vmware, NULL };
static int drivers_registered;

void gantry_drivers_init(void)
{
	if (drivers_registered)
		return;
	/* Register in source order; matching does not depend on factory order. */
	gantry_driver_register(&generic_factory);
	gantry_driver_register(&bochs_factory);
	gantry_driver_register(&vmware_factory);
	drivers_registered = 1;
}
