// SPDX-License-Identifier: GPL-3.0-only
// KineticOS 2FA Codes: SHA-1, HMAC-SHA1, Base32 and TOTP. Clean-room implementation
// of FIPS 180-4, RFC 2104, RFC 4648 and RFC 6238. No firmware dependencies.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KINETIC_SHA1_DIGEST_LEN 20
#define KINETIC_SHA1_BLOCK_LEN  64

/* TOTP time step in seconds (RFC 6238 default). */
#define KINETIC_TOTP_PERIOD 30

void kinetic_sha1(const uint8_t* data, size_t len, uint8_t out[KINETIC_SHA1_DIGEST_LEN]);

void kinetic_hmac_sha1(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* msg,
    size_t msg_len,
    uint8_t out[KINETIC_SHA1_DIGEST_LEN]);

/* Decodes RFC 4648 Base32. Case-insensitive; spaces, hyphens and '=' padding
 * are skipped. Returns the number of bytes written, or 0 on an invalid
 * character, an empty secret, or overflow of `out_size`. */
size_t kinetic_base32_decode(const char* text, size_t text_len, uint8_t* out, size_t out_size);

/* Six-digit TOTP code (0..999999) for a UTC Unix time. */
uint32_t kinetic_totp_code(const uint8_t* key, size_t key_len, uint32_t unix_utc);
