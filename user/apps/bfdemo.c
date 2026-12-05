// SPDX-License-Identifier: GPL-2.0-only
/* bfdemo: example board brute-force + Wi-Fi byte-stream SDK program. */
#include "../sdk/bf.h"

int main(void)
{
	struct hx_bf_iter it;
	struct hix_wifi_cfg cfg;
	char cand[BF_MAX_LEN + 1];
	char rx[64];
	const char *target = "ab";
	long n;

	hx_bf_banner();
	hx_steel_set_fps(30);

	memset(&cfg, 0, sizeof(cfg));
	memcpy(cfg.ssid, "lab-ap", 7);
	memcpy(cfg.login, "board", 6);
	memcpy(cfg.password, "demo1234", 9);
	if (hx_wifi_connect(&cfg) == 0) {
		hx_net_send("PING", 4);
		n = hx_net_recv(rx, sizeof(rx) - 1);
		if (n > 0) {
			rx[n] = '\0';
			hx_printf("net loopback: %s (%d bytes)\n", rx, (int)n);
		}
	}

	hx_bf_init(&it, "abc", 1, 2, 0);
	while (hx_bf_next(&it, cand)) {
		if (hx_strcmp(cand, target) == 0) {
			hx_bf_render_status(&it, cand);
			hx_printf("\nmatch found: '%s' in %u tries\n",
				  cand, (unsigned int)it.attempts);
			return 0;
		}
	}
	hx_puts("\nnot found\n");
	return 1;
}
