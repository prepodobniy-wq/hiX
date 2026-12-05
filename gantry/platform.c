/* SPDX-License-Identifier: GPL-2.0-only */
#include <hix/kernel.h>
#include <hix/driver.h>
#include <hix/version.h>
#include <hix/pci.h>
#include <gantry/gantry.h>
#include <gantry/kit.h>
#include <gantry/tweak.h>

static void scan_pci(gantry_node *bus)
{
	int dev, fn;
	for (dev = 0; dev < 32; dev++) {
		for (fn = 0; fn < 8; fn++) {
			u32 id = pci_read32(0, dev, fn, 0);
			if ((id & 0xffff) == 0xffff) {
				if (fn == 0) break;
				continue;
			}
			gantry_add_pci_device(bus, dev, fn, id, pci_read32(0, dev, fn, 8),
				pci_read32(0, dev, fn, 0x10), pci_read32(0, dev, fn, 0x14));
			if (fn == 0 && !(pci_read32(0, dev, 0, 0x0c) & 0x800000))
				break;
		}
	}
}

static void build_registry(gantry_node *root)
{
	const struct hix_driver *driver;
	gantry_node *kernel = gantry_node_create("Kernel", HIX_NAME);
	gantry_node *drivers = gantry_node_create("Drivers", "drivers");
	gantry_node *pci = gantry_node_create("PCIBus", "pci0");
	unsigned int i;
	if (!kernel || !drivers || !pci) return;
	gantry_node_set(kernel, "release", HIX_RELEASE);
	gantry_node_set(kernel, "layers", AETHER_NAME " " QUBIX_NAME " " STEEL_NAME);
	gantry_node_attach(root, kernel);
	for (i = 0; (driver = driver_get(i)) != NULL; i++) {
		gantry_node *node = gantry_node_create("HixDriver", driver->name);
		char level[4];
		if (!node) continue;
		snprintf(level, sizeof(level), "%d", driver->level);
		gantry_node_set(node, "class", driver->kind);
		gantry_node_set(node, "level", level);
		gantry_node_set(node, "state", driver_state_name(driver->state));
		gantry_node_attach(drivers, node);
	}
	gantry_node_attach(root, drivers);
	scan_pci(pci);
	gantry_node_attach(root, pci);
}

void gantry_boot(void)
{
	gantry_node *root;
	int started;
	gantry_drivers_init();
	gantry_tweaks_init();
	root = gantry_registry_root();
	build_registry(root);
	gantry_kits_init(root);
	gantry_tweaks_boot(root);
	started = gantry_registry_match(root);
	pr_notice("%s: %u nodes, %d of %d drivers started\n", GANTRY_NAME,
		gantry_node_tree_count(root), started, gantry_driver_factory_count());
}

int gantry_format(char *buf, size_t size)
{
	return gantry_registry_format(gantry_registry_root(), buf, size);
}

unsigned gantry_node_count(void)
{
	return gantry_node_tree_count(gantry_registry_root());
}
