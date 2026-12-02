// SPDX-License-Identifier: GPL-3.0-only
// KineticOS 2FA Codes: SHA-1, HMAC-SHA1, Base32 and TOTP. Clean-room implementation.
#include "kinetic_totp_crypto.h"

#include <string.h>

/* ---- SHA-1 (FIPS 180-4) ---- */

typedef struct {
    uint32_t h[5];
    uint8_t block[KINETIC_SHA1_BLOCK_LEN];
    uint32_t block_len;
    uint32_t total_len; /* Bytes. Inputs here are tiny, so 32 bits is plenty. */
} KineticSha1;

static uint32_t rol32(uint32_t value, unsigned bits) {
    return (value << bits) | (value >> (32u - bits));
}

static void sha1_transform(uint32_t h[5], const uint8_t block[KINETIC_SHA1_BLOCK_LEN]) {
    uint32_t w[16];
    for(unsigned i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for(unsigned i = 0; i < 80; i++) {
        /* Rolling 16-word message schedule. */
        if(i >= 16) {
            w[i & 15] = rol32(
                w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15], 1);
        }
        uint32_t f;
        uint32_t k;
        if(i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999u;
        } else if(i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if(i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        uint32_t t = rol32(a, 5) + f + e + k + w[i & 15];
        e = d;
        d = c;
        c = rol32(b, 30);
        b = a;
        a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
}

static void sha1_init(KineticSha1* ctx) {
    ctx->h[0] = 0x67452301u;
    ctx->h[1] = 0xEFCDAB89u;
    ctx->h[2] = 0x98BADCFEu;
    ctx->h[3] = 0x10325476u;
    ctx->h[4] = 0xC3D2E1F0u;
    ctx->block_len = 0;
    ctx->total_len = 0;
}

static void sha1_update(KineticSha1* ctx, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        ctx->block[ctx->block_len++] = data[i];
        if(ctx->block_len == KINETIC_SHA1_BLOCK_LEN) {
            sha1_transform(ctx->h, ctx->block);
            ctx->block_len = 0;
        }
    }
    ctx->total_len += (uint32_t)len;
}

static void sha1_final(KineticSha1* ctx, uint8_t out[KINETIC_SHA1_DIGEST_LEN]) {
    const uint32_t bits_hi = ctx->total_len >> 29;
    const uint32_t bits_lo = ctx->total_len << 3;

    ctx->block[ctx->block_len++] = 0x80;
    if(ctx->block_len > 56) {
        while(ctx->block_len < KINETIC_SHA1_BLOCK_LEN) ctx->block[ctx->block_len++] = 0;
        sha1_transform(ctx->h, ctx->block);
        ctx->block_len = 0;
    }
    while(ctx->block_len < 56) ctx->block[ctx->block_len++] = 0;
    for(unsigned i = 0; i < 4; i++) {
        ctx->block[56 + i] = (uint8_t)(bits_hi >> (24 - 8 * i));
        ctx->block[60 + i] = (uint8_t)(bits_lo >> (24 - 8 * i));
    }
    sha1_transform(ctx->h, ctx->block);

    for(unsigned i = 0; i < 5; i++) {
        out[i * 4] = (uint8_t)(ctx->h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)ctx->h[i];
    }
}

void kinetic_sha1(const uint8_t* data, size_t len, uint8_t out[KINETIC_SHA1_DIGEST_LEN]) {
    KineticSha1 ctx;
    sha1_init(&ctx);
    sha1_update(&ctx, data, len);
    sha1_final(&ctx, out);
}

/* ---- HMAC-SHA1 (RFC 2104) ---- */

void kinetic_hmac_sha1(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* msg,
    size_t msg_len,
    uint8_t out[KINETIC_SHA1_DIGEST_LEN]) {
    uint8_t key_block[KINETIC_SHA1_BLOCK_LEN];
    memset(key_block, 0, sizeof(key_block));
    if(key_len > KINETIC_SHA1_BLOCK_LEN) {
        kinetic_sha1(key, key_len, key_block);
    } else if(key_len > 0) {
        memcpy(key_block, key, key_len);
    }

    uint8_t pad[KINETIC_SHA1_BLOCK_LEN];
    uint8_t inner[KINETIC_SHA1_DIGEST_LEN];
    KineticSha1 ctx;

    for(unsigned i = 0; i < KINETIC_SHA1_BLOCK_LEN; i++) pad[i] = key_block[i] ^ 0x36;
    sha1_init(&ctx);
    sha1_update(&ctx, pad, sizeof(pad));
    sha1_update(&ctx, msg, msg_len);
    sha1_final(&ctx, inner);

    for(unsigned i = 0; i < KINETIC_SHA1_BLOCK_LEN; i++) pad[i] = key_block[i] ^ 0x5C;
    sha1_init(&ctx);
    sha1_update(&ctx, pad, sizeof(pad));
    sha1_update(&ctx, inner, sizeof(inner));
    sha1_final(&ctx, out);

    memset(key_block, 0, sizeof(key_block));
    memset(pad, 0, sizeof(pad));
}

/* ---- Base32 (RFC 4648) ---- */

size_t kinetic_base32_decode(const char* text, size_t text_len, uint8_t* out, size_t out_size) {
    uint32_t buffer = 0;
    unsigned bits = 0;
    size_t written = 0;

    for(size_t i = 0; i < text_len; i++) {
        char ch = text[i];
        if(ch == '\0') break;
        if(ch == ' ' || ch == '-' || ch == '=' || ch == '\t') continue;

        uint32_t value;
        if(ch >= 'A' && ch <= 'Z') {
            value = (uint32_t)(ch - 'A');
        } else if(ch >= 'a' && ch <= 'z') {
            value = (uint32_t)(ch - 'a');
        } else if(ch >= '2' && ch <= '7') {
            value = (uint32_t)(ch - '2') + 26u;
        } else {
            return 0;
        }

        buffer = (buffer << 5) | value;
        bits += 5;
        if(bits >= 8) {
            bits -= 8;
            if(written >= out_size) return 0;
            out[written++] = (uint8_t)(buffer >> bits);
            buffer &= (1u << bits) - 1u;
        }
    }
    return written;
}

/* ---- TOTP (RFC 6238 over RFC 4226 truncation) ---- */

uint32_t kinetic_totp_code(const uint8_t* key, size_t key_len, uint32_t unix_utc) {
    const uint32_t counter = unix_utc / KINETIC_TOTP_PERIOD;
    /* 8-byte big-endian counter; the high word stays zero until 2106. */
    uint8_t msg[8] = {
        0,
        0,
        0,
        0,
        (uint8_t)(counter >> 24),
        (uint8_t)(counter >> 16),
        (uint8_t)(counter >> 8),
        (uint8_t)counter,
    };

    uint8_t mac[KINETIC_SHA1_DIGEST_LEN];
    kinetic_hmac_sha1(key, key_len, msg, sizeof(msg), mac);

    const unsigned offset = mac[KINETIC_SHA1_DIGEST_LEN - 1] & 0x0F;
    const uint32_t binary = ((uint32_t)(mac[offset] & 0x7F) << 24) |
                            ((uint32_t)mac[offset + 1] << 16) | ((uint32_t)mac[offset + 2] << 8) |
                            (uint32_t)mac[offset + 3];
    memset(mac, 0, sizeof(mac));
    return binary % 1000000u;
}
