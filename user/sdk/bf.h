/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * libhix board / brute-force SDK helper ("Powered by hiX 32-bit").
 * Designed for small board displays and rate-limited candidate iteration.
 */
#ifndef HIX_SDK_BF_H
#define HIX_SDK_BF_H

#include "hix.h"

#define HIX_POWERED_BY	"Powered by hiX 32-bit"
#define BF_MAX_LEN	32

struct hx_bf_iter {
	const char *charset;
	unsigned int charset_len;
	unsigned int min_len;
	unsigned int max_len;
	unsigned int cur_len;
	unsigned char idx[BF_MAX_LEN];
	unsigned long attempts;
	unsigned long start_ms;
	unsigned int delay_ms;
};

static inline void hx_bf_init(struct hx_bf_iter *it, const char *charset,
			      unsigned int min_len, unsigned int max_len,
			      unsigned int delay_ms)
{
	unsigned int i;

	it->charset = charset;
	it->charset_len = hx_strlen(charset);
	it->min_len = min_len ? min_len : 1;
	it->max_len = max_len > BF_MAX_LEN ? BF_MAX_LEN : max_len;
	it->cur_len = it->min_len;
	for (i = 0; i < BF_MAX_LEN; i++)
		it->idx[i] = 0;
	it->attempts = 0;
	it->start_ms = (unsigned long)hx_uptime_ms();
	it->delay_ms = delay_ms;
}

/* writes next candidate into @out (NUL-terminated); returns 1 or 0 if done */
static inline int hx_bf_next(struct hx_bf_iter *it, char *out)
{
	unsigned int i;

	if (it->cur_len > it->max_len || it->charset_len == 0)
		return 0;

	for (i = 0; i < it->cur_len; i++)
		out[i] = it->charset[it->idx[i]];
	out[it->cur_len] = '\0';
	it->attempts++;

	if (it->delay_ms)
		hx_sleep_ms(it->delay_ms);

	for (i = it->cur_len; i > 0; i--) {
		it->idx[i - 1]++;
		if (it->idx[i - 1] < it->charset_len)
			return 1;
		it->idx[i - 1] = 0;
	}
	it->cur_len++;
	return 1;
}

static inline void hx_bf_banner(void)
{
	hx_printf("========================================\n");
	hx_printf("  %s\n", HIX_POWERED_BY);
	hx_printf("========================================\n");
}

static inline void hx_bf_render_status(const struct hx_bf_iter *it,
				       const char *current)
{
	unsigned long elapsed = (unsigned long)hx_uptime_ms() - it->start_ms;
	unsigned long rate = elapsed ? (it->attempts * 1000ul) / elapsed : 0;

	hx_printf("\r[%s] try:%u (%u/s) cur:%s   ",
		  HIX_POWERED_BY, (unsigned int)it->attempts,
		  (unsigned int)rate, current);
}

#endif /* HIX_SDK_BF_H */
