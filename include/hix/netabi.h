/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * hix networking & Wi-Fi ABI: shared between kernel/net.c and user/sdk/hix.h.
 */
#ifndef _HIX_NETABI_H
#define _HIX_NETABI_H

#define HIX_NET_ABI			1
#define HIX_WIFI_SSID_MAX		32
#define HIX_WIFI_USER_MAX		32
#define HIX_WIFI_PASS_MAX		64
#define HIX_NET_PKT_MAX			1024

#define HIX_NET_OP_WIFI_CONNECT		1
#define HIX_NET_OP_WIFI_DISCONNECT	2
#define HIX_NET_OP_WIFI_STATUS		3
#define HIX_NET_OP_SEND			4
#define HIX_NET_OP_RECV			5

#define HIX_WIFI_STATE_DOWN		0
#define HIX_WIFI_STATE_CONNECTING	1
#define HIX_WIFI_STATE_CONNECTED	2

struct hix_wifi_cfg {
	char ssid[HIX_WIFI_SSID_MAX];
	char login[HIX_WIFI_USER_MAX];
	char password[HIX_WIFI_PASS_MAX];
	unsigned int state;
	unsigned int rssi;
};

struct hix_net_req {
	unsigned int abi;
	unsigned int flags;
	void *buf;
	unsigned int len;
	unsigned int result;
};

#endif /* _HIX_NETABI_H */
