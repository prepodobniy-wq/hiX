// SPDX-License-Identifier: GPL-2.0-only
/*
 * hix: pure-C RFC 8439 ChaCha20-Poly1305 implementation (ring 0).
 * Replaces the optional Rust crate so the kernel builds with C only.
 */
#include <hix/kernel.h>
#include <hix/cryptoabi.h>

static inline u32 load32_le(const u8 *p)
{
	return (u32)p[0] | ((u32)p[1] << 8) |
	       ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline void store32_le(u8 *p, u32 v)
{
	p[0] = (u8)(v & 0xFF);
	p[1] = (u8)((v >> 8) & 0xFF);
	p[2] = (u8)((v >> 16) & 0xFF);
	p[3] = (u8)((v >> 24) & 0xFF);
}

static inline void store64_le(u8 *p, u64 v)
{
	store32_le(p, (u32)(v & 0xFFFFFFFFu));
	store32_le(p + 4, (u32)(v >> 32));
}

static inline u32 rotl32(u32 v, int n)
{
	return (v << n) | (v >> (32 - n));
}

#define QR(a, b, c, d) do { \
	a += b; d ^= a; d = rotl32(d, 16); \
	c += d; b ^= c; b = rotl32(b, 12); \
	a += b; d ^= a; d = rotl32(d, 8);  \
	c += d; b ^= c; b = rotl32(b, 7);  \
} while (0)

static void chacha20_block(const u8 key[32], u32 counter,
			   const u8 nonce[12], u8 out[64])
{
	u32 state[16], x[16];
	int i;

	state[0] = 0x61707865u;
	state[1] = 0x3320646eu;
	state[2] = 0x79622d32u;
	state[3] = 0x6b206574u;
	for (i = 0; i < 8; i++)
		state[4 + i] = load32_le(key + i * 4);
	state[12] = counter;
	state[13] = load32_le(nonce);
	state[14] = load32_le(nonce + 4);
	state[15] = load32_le(nonce + 8);

	memcpy(x, state, sizeof(x));
	for (i = 0; i < 10; i++) {
		QR(x[0], x[4], x[8],  x[12]);
		QR(x[1], x[5], x[9],  x[13]);
		QR(x[2], x[6], x[10], x[14]);
		QR(x[3], x[7], x[11], x[15]);
		QR(x[0], x[5], x[10], x[15]);
		QR(x[1], x[6], x[11], x[12]);
		QR(x[2], x[7], x[8],  x[13]);
		QR(x[3], x[4], x[9],  x[14]);
	}
	for (i = 0; i < 16; i++)
		store32_le(out + i * 4, x[i] + state[i]);
}

static void chacha20_xor_bytes(const u8 key[32], u32 counter,
			       const u8 nonce[12], u8 *data, u32 len)
{
	u8 block[64];
	u32 off = 0;

	while (off < len) {
		u32 n = len - off;
		u32 i;

		if (n > 64)
			n = 64;
		chacha20_block(key, counter++, nonce, block);
		for (i = 0; i < n; i++)
			data[off + i] ^= block[i];
		off += n;
	}
	memset(block, 0, sizeof(block));
}

/* ---- Poly1305 (Donna 32-bit limbs, no 128-bit arithmetic needed) ---- */

struct poly1305_ctx {
	u32 r[5];
	u32 h[5];
	u32 pad[4];
	u8 buf[16];
	u32 leftover;
};

static void poly1305_init(struct poly1305_ctx *st, const u8 key[32])
{
	st->r[0] = (load32_le(key + 0)) & 0x3ffffffu;
	st->r[1] = (load32_le(key + 3) >> 2) & 0x3ffff03u;
	st->r[2] = (load32_le(key + 6) >> 4) & 0x3ffc0ffu;
	st->r[3] = (load32_le(key + 9) >> 6) & 0x3f03fffu;
	st->r[4] = (load32_le(key + 12) >> 8) & 0x00fffffu;

	st->h[0] = st->h[1] = st->h[2] = st->h[3] = st->h[4] = 0;
	st->pad[0] = load32_le(key + 16);
	st->pad[1] = load32_le(key + 20);
	st->pad[2] = load32_le(key + 24);
	st->pad[3] = load32_le(key + 28);
	st->leftover = 0;
}

static void poly1305_blocks(struct poly1305_ctx *st, const u8 *m, u32 bytes,
			    u32 hibit)
{
	u32 r0 = st->r[0], r1 = st->r[1], r2 = st->r[2],
	    r3 = st->r[3], r4 = st->r[4];
	u32 s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
	u32 h0 = st->h[0], h1 = st->h[1], h2 = st->h[2],
	    h3 = st->h[3], h4 = st->h[4];

	while (bytes >= 16) {
		u64 d0, d1, d2, d3, d4;
		u32 c;

		h0 += (load32_le(m + 0)) & 0x3ffffffu;
		h1 += (load32_le(m + 3) >> 2) & 0x3ffffffu;
		h2 += (load32_le(m + 6) >> 4) & 0x3ffffffu;
		h3 += (load32_le(m + 9) >> 6) & 0x3ffffffu;
		h4 += (load32_le(m + 12) >> 8) | hibit;

		d0 = (u64)h0 * r0 + (u64)h1 * s4 + (u64)h2 * s3 +
		     (u64)h3 * s2 + (u64)h4 * s1;
		d1 = (u64)h0 * r1 + (u64)h1 * r0 + (u64)h2 * s4 +
		     (u64)h3 * s3 + (u64)h4 * s2;
		d2 = (u64)h0 * r2 + (u64)h1 * r1 + (u64)h2 * r0 +
		     (u64)h3 * s4 + (u64)h4 * s3;
		d3 = (u64)h0 * r3 + (u64)h1 * r2 + (u64)h2 * r1 +
		     (u64)h3 * r0 + (u64)h4 * s4;
		d4 = (u64)h0 * r4 + (u64)h1 * r3 + (u64)h2 * r2 +
		     (u64)h3 * r1 + (u64)h4 * r0;

		c = (u32)(d0 >> 26); h0 = (u32)d0 & 0x3ffffffu;
		d1 += c; c = (u32)(d1 >> 26); h1 = (u32)d1 & 0x3ffffffu;
		d2 += c; c = (u32)(d2 >> 26); h2 = (u32)d2 & 0x3ffffffu;
		d3 += c; c = (u32)(d3 >> 26); h3 = (u32)d3 & 0x3ffffffu;
		d4 += c; c = (u32)(d4 >> 26); h4 = (u32)d4 & 0x3ffffffu;
		h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffffu;
		h1 += c;

		m += 16;
		bytes -= 16;
	}
	st->h[0] = h0; st->h[1] = h1; st->h[2] = h2;
	st->h[3] = h3; st->h[4] = h4;
}

static void poly1305_update(struct poly1305_ctx *st, const u8 *m, u32 bytes)
{
	if (st->leftover) {
		u32 want = 16 - st->leftover;

		if (want > bytes)
			want = bytes;
		memcpy(st->buf + st->leftover, m, want);
		bytes -= want;
		m += want;
		st->leftover += want;
		if (st->leftover < 16)
			return;
		poly1305_blocks(st, st->buf, 16, 1u << 24);
		st->leftover = 0;
	}
	if (bytes >= 16) {
		u32 want = bytes & ~15u;

		poly1305_blocks(st, m, want, 1u << 24);
		m += want;
		bytes -= want;
	}
	if (bytes) {
		memcpy(st->buf, m, bytes);
		st->leftover = bytes;
	}
}

static void poly1305_finish(struct poly1305_ctx *st, u8 mac[16])
{
	u32 h0, h1, h2, h3, h4, c;
	u32 g0, g1, g2, g3, g4, mask;
	u64 f;

	if (st->leftover) {
		u32 i = st->leftover;

		st->buf[i++] = 1;
		while (i < 16)
			st->buf[i++] = 0;
		poly1305_blocks(st, st->buf, 16, 0);
	}

	h0 = st->h[0]; h1 = st->h[1]; h2 = st->h[2];
	h3 = st->h[3]; h4 = st->h[4];

	c = h1 >> 26; h1 &= 0x3ffffffu;
	h2 += c; c = h2 >> 26; h2 &= 0x3ffffffu;
	h3 += c; c = h3 >> 26; h3 &= 0x3ffffffu;
	h4 += c; c = h4 >> 26; h4 &= 0x3ffffffu;
	h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffffu;
	h1 += c;

	g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3ffffffu;
	g1 = h1 + c; c = g1 >> 26; g1 &= 0x3ffffffu;
	g2 = h2 + c; c = g2 >> 26; g2 &= 0x3ffffffu;
	g3 = h3 + c; c = g3 >> 26; g3 &= 0x3ffffffu;
	g4 = h4 + c - (1u << 26);

	mask = (g4 >> 31) - 1;
	g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
	mask = ~mask;
	h0 = (h0 & mask) | g0;
	h1 = (h1 & mask) | g1;
	h2 = (h2 & mask) | g2;
	h3 = (h3 & mask) | g3;
	h4 = (h4 & mask) | g4;

	h0 = ((h0) | (h1 << 26)) & 0xffffffffu;
	h1 = ((h1 >> 6) | (h2 << 20)) & 0xffffffffu;
	h2 = ((h2 >> 12) | (h3 << 14)) & 0xffffffffu;
	h3 = ((h3 >> 18) | (h4 << 8)) & 0xffffffffu;

	f = (u64)h0 + st->pad[0]; h0 = (u32)f;
	f = (u64)h1 + st->pad[1] + (f >> 32); h1 = (u32)f;
	f = (u64)h2 + st->pad[2] + (f >> 32); h2 = (u32)f;
	f = (u64)h3 + st->pad[3] + (f >> 32); h3 = (u32)f;

	store32_le(mac + 0, h0);
	store32_le(mac + 4, h1);
	store32_le(mac + 8, h2);
	store32_le(mac + 12, h3);
	memset(st, 0, sizeof(*st));
}

static void aead_mac(const u8 key[32], const u8 nonce[12],
		     const u8 *aad, u32 aad_len,
		     const u8 *ct, u32 ct_len, u8 tag[16])
{
	static const u8 zeros[16] = { 0 };
	u8 poly_key[64];
	u8 lens[16];
	struct poly1305_ctx st;

	chacha20_block(key, 0, nonce, poly_key);
	poly1305_init(&st, poly_key);
	if (aad_len) {
		poly1305_update(&st, aad, aad_len);
		if (aad_len & 15u)
			poly1305_update(&st, zeros, 16u - (aad_len & 15u));
	}
	if (ct_len) {
		poly1305_update(&st, ct, ct_len);
		if (ct_len & 15u)
			poly1305_update(&st, zeros, 16u - (ct_len & 15u));
	}
	store64_le(lens, (u64)aad_len);
	store64_le(lens + 8, (u64)ct_len);
	poly1305_update(&st, lens, 16);
	poly1305_finish(&st, tag);
	memset(poly_key, 0, sizeof(poly_key));
}

/* ---- public C ABI called by qubix/crypto.c -------------------------- */

long hix_c_crypto_abi_version(void)
{
	return HIX_CRYPTO_ABI;
}

long hix_c_chacha20_xor(const u8 *key, const u8 *nonce, u32 counter,
			u8 *data, u32 len)
{
	if (!key || !nonce || (len && !data))
		return -EINVAL;
	if (len)
		chacha20_xor_bytes(key, counter, nonce, data, len);
	return 0;
}

long hix_c_aead_seal(const u8 *key, const u8 *nonce,
		     const u8 *aad, u32 aad_len,
		     const u8 *input, u32 len, u8 *output, u8 *tag)
{
	if (!key || !nonce || !tag || (aad_len && !aad) ||
	    (len && (!input || !output)))
		return -EINVAL;
	if (len && input != output)
		memmove(output, input, len);
	if (len)
		chacha20_xor_bytes(key, 1, nonce, output, len);
	aead_mac(key, nonce, aad, aad_len, output, len, tag);
	return 0;
}

long hix_c_aead_open(const u8 *key, const u8 *nonce,
		     const u8 *aad, u32 aad_len,
		     const u8 *input, u32 len, u8 *output, const u8 *tag)
{
	u8 expected[16];
	u8 diff = 0;
	u32 i;

	if (!key || !nonce || !tag || (aad_len && !aad) ||
	    (len && (!input || !output)))
		return -EINVAL;
	aead_mac(key, nonce, aad, aad_len, input, len, expected);
	for (i = 0; i < 16; i++)
		diff |= expected[i] ^ tag[i];
	memset(expected, 0, sizeof(expected));
	if (diff != 0) {
		if (len)
			memset(output, 0, len);
		return -EBADMSG;
	}
	if (len && input != output)
		memmove(output, input, len);
	if (len)
		chacha20_xor_bytes(key, 1, nonce, output, len);
	return 0;
}

long hix_c_crypto_selftest(void)
{
	/* RFC 8439 Section 2.8.2 test vector */
	static const u8 key[32] = {
		0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
		0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f,
		0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
		0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f
	};
	static const u8 nonce[12] = {
		0x07, 0x00, 0x00, 0x00, 0x40, 0x41, 0x42, 0x43,
		0x44, 0x45, 0x46, 0x47
	};
	static const u8 aad[12] = {
		0x50, 0x51, 0x52, 0x53, 0xc0, 0xc1, 0xc2, 0xc3,
		0xc4, 0xc5, 0xc6, 0xc7
	};
	static const u8 pt[] =
		"Ladies and Gentlemen of the class of '99: "
		"If I could offer you only one tip for the future, "
		"sunscreen would be it.";
	static const u8 exp_tag[16] = {
		0x1a, 0xe1, 0x0b, 0x59, 0x4f, 0x09, 0xe2, 0x6a,
		0x7e, 0x90, 0x2e, 0xcb, 0xd0, 0x60, 0x06, 0x91
	};
	u8 ct[114], dec[114], tag[16];
	u32 len = sizeof(pt) - 1;

	if (hix_c_aead_seal(key, nonce, aad, sizeof(aad), pt, len, ct, tag) != 0)
		return -EIO;
	if (memcmp(tag, exp_tag, 16) != 0)
		return -EIO;
	if (hix_c_aead_open(key, nonce, aad, sizeof(aad), ct, len, dec, tag) != 0)
		return -EIO;
	if (memcmp(dec, pt, len) != 0)
		return -EIO;
	tag[0] ^= 0x01;
	if (hix_c_aead_open(key, nonce, aad, sizeof(aad), ct, len, dec, tag) == 0)
		return -EIO;
	return 0;
}
