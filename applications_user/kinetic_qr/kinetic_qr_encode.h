#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Clean-room QR Code Model 2 encoder: versions 1 to 4, byte mode,
 * error correction level L, fixed mask pattern 0 (ISO/IEC 18004). */

#define KQR_VERSION_MAX 4
#define KQR_SIZE_MAX    (17 + 4 * KQR_VERSION_MAX) /* 33 modules */
/* Byte-mode capacity of version 4-L. */
#define KQR_PAYLOAD_MAX 78

typedef struct {
    uint8_t version; /* 1..4, 0 when nothing is encoded */
    uint8_t size; /* 17 + 4 * version */
    /* One row per y, bit x set for a dark module. */
    uint64_t rows[KQR_SIZE_MAX];
} KqrCode;

/* Encodes `len` bytes in the smallest version that holds them.
 * Returns false (and clears `code`) when the payload exceeds KQR_PAYLOAD_MAX. */
bool kqr_encode(KqrCode* code, const uint8_t* data, size_t len);

static inline bool kqr_module(const KqrCode* code, uint8_t x, uint8_t y) {
    return (code->rows[y] >> x) & 1u;
}
