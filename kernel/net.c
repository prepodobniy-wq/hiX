// SPDX-License-Identifier: GPL-2.0-only
/*
 * hix: minimal kernel networking & Wi-Fi credential / byte-stream subsystem.
 * Supports pluggable hardware ops (e.g. UART/SPI Wi-Fi bridge or PCI NIC) and
 * falls back to an internal loopback ring buffer when no radio is attached.
 */
#define pr_fmt(fmt) "net: " fmt

#include <hix/kernel.h>
#include <hix/netabi.h>
#include <hix/spinlock.h>
#include <qubix/syscall.h>

#define NET_RING_SIZE	4096

struct hix_net_ops {
	int (*connect)(const struct hix_wifi_cfg *cfg);
	void (*disconnect)(void);
	int (*tx_bytes)(const u8 *data, u32 len);
};

static struct hix_wifi_cfg wifi_cfg;
static u8 rx_ring[NET_RING_SIZE];
static u32 rx_head, rx_tail;
static spinlock_t net_lock;
static const struct hix_net_ops *hw_ops;

void hix_net_init(void)
{
	spin_lock_init(&net_lock);
	memset(&wifi_cfg, 0, sizeof(wifi_cfg));
	rx_head = rx_tail = 0;
	pr_info("kernel net/wifi subsystem initialized\n");
}

void hix_net_register_ops(const struct hix_net_ops *ops)
{
	hw_ops = ops;
}

void hix_net_rx_push(const u8 *data, u32 len)
{
	u32 i;
	unsigned long flags;

	spin_lock_irqsave(&net_lock, flags);
	for (i = 0; i < len; i++) {
		u32 next = (rx_head + 1) % NET_RING_SIZE;

		if (next == rx_tail)
			break;
		rx_ring[rx_head] = data[i];
		rx_head = next;
	}
	spin_unlock_irqrestore(&net_lock, flags);
}

static long net_wifi_connect(const struct hix_wifi_cfg *ucfg)
{
	struct hix_wifi_cfg cfg;
	unsigned long flags;

	if (!qubix_user_range_ok(ucfg, sizeof(cfg), false))
		return -EFAULT;
	memcpy(&cfg, ucfg, sizeof(cfg));
	cfg.ssid[HIX_WIFI_SSID_MAX - 1] = '\0';
	cfg.login[HIX_WIFI_USER_MAX - 1] = '\0';
	cfg.password[HIX_WIFI_PASS_MAX - 1] = '\0';
	if (!cfg.ssid[0])
		return -EINVAL;

	if (hw_ops && hw_ops->connect) {
		int rc = hw_ops->connect(&cfg);

		if (rc < 0)
			return rc;
	}
	spin_lock_irqsave(&net_lock, flags);
	wifi_cfg = cfg;
	wifi_cfg.state = HIX_WIFI_STATE_CONNECTED;
	wifi_cfg.rssi = 85;
	spin_unlock_irqrestore(&net_lock, flags);
	pr_info("wifi connected to '%s' (login='%s')\n",
		wifi_cfg.ssid, wifi_cfg.login[0] ? wifi_cfg.login : "-");
	return 0;
}

long qubix_sys_net(long op, struct hix_net_req *ureq)
{
	struct hix_net_req req;
	u8 tmp[HIX_NET_PKT_MAX];
	u32 n, i;
	unsigned long flags;

	if (!qubix_user_range_ok(ureq, sizeof(req), true))
		return -EFAULT;
	memcpy(&req, ureq, sizeof(req));
	if (req.abi != HIX_NET_ABI)
		return -EINVAL;

	switch (op) {
	case HIX_NET_OP_WIFI_CONNECT:
		return net_wifi_connect((const struct hix_wifi_cfg *)req.buf);
	case HIX_NET_OP_WIFI_DISCONNECT:
		if (hw_ops && hw_ops->disconnect)
			hw_ops->disconnect();
		spin_lock_irqsave(&net_lock, flags);
		memset(&wifi_cfg, 0, sizeof(wifi_cfg));
		wifi_cfg.state = HIX_WIFI_STATE_DOWN;
		spin_unlock_irqrestore(&net_lock, flags);
		return 0;
	case HIX_NET_OP_WIFI_STATUS:
		if (req.len < sizeof(wifi_cfg) ||
		    !qubix_user_range_ok(req.buf, sizeof(wifi_cfg), true))
			return -EFAULT;
		spin_lock_irqsave(&net_lock, flags);
		memcpy(req.buf, &wifi_cfg, sizeof(wifi_cfg));
		memset(((struct hix_wifi_cfg *)req.buf)->password, 0,
		       HIX_WIFI_PASS_MAX);
		spin_unlock_irqrestore(&net_lock, flags);
		return 0;
	case HIX_NET_OP_SEND:
		if (wifi_cfg.state != HIX_WIFI_STATE_CONNECTED)
			return -ENETDOWN;
		n = req.len > HIX_NET_PKT_MAX ? HIX_NET_PKT_MAX : req.len;
		if (n && !qubix_user_range_ok(req.buf, n, false))
			return -EFAULT;
		if (n)
			memcpy(tmp, req.buf, n);
		if (hw_ops && hw_ops->tx_bytes)
			return hw_ops->tx_bytes(tmp, n);
		hix_net_rx_push(tmp, n);
		return (long)n;
	case HIX_NET_OP_RECV:
		n = req.len > HIX_NET_PKT_MAX ? HIX_NET_PKT_MAX : req.len;
		if (n && !qubix_user_range_ok(req.buf, n, true))
			return -EFAULT;
		spin_lock_irqsave(&net_lock, flags);
		for (i = 0; i < n && rx_tail != rx_head; i++) {
			tmp[i] = rx_ring[rx_tail];
			rx_tail = (rx_tail + 1) % NET_RING_SIZE;
		}
		spin_unlock_irqrestore(&net_lock, flags);
		if (i)
			memcpy(req.buf, tmp, i);
		return (long)i;
	default:
		return -EINVAL;
	}
}
