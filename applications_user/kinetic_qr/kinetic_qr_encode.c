#include "kinetic_qr_encode.h"

#include <string.h>

/* Level L, one Reed-Solomon block for every version 1..4.
 * Index 0 is unused. Total codewords = data + ECC = 26, 44, 70, 100. */
static const uint8_t kqr_data_codewords[KQR_VERSION_MAX + 1] = {0, 19, 34, 55, 80};
static const uint8_t kqr_ecc_codewords[KQR_VERSION_MAX + 1] = {0, 7, 10, 15, 20};
#define KQR_CODEWORDS_MAX 100
#define KQR_ECC_MAX       20

/* Error correction level L is format bits 01; mask pattern 0 is 000. */
#define KQR_FORMAT_DATA ((1u << 3) | 0u)

typedef struct {
    KqrCode* code;
    uint64_t function[KQR_SIZE_MAX]; /* modules reserved for patterns */
} KqrBuilder;

/* ---- module helpers ---- */

static void kqr_set(KqrBuilder* b, int x, int y, bool dark, bool function) {
    uint64_t bit = (uint64_t)1 << x;
    if(dark) {
        b->code->rows[y] |= bit;
    } else {
        b->code->rows[y] &= ~bit;
    }
    if(function) b->function[y] |= bit;
}

static bool kqr_is_function(const KqrBuilder* b, int x, int y) {
    return (b->function[y] >> x) & 1u;
}

/* ---- Reed-Solomon over GF(256), primitive polynomial x^8+x^4+x^3+x^2+1 ---- */

static uint8_t kqr_gf_mul(uint8_t a, uint8_t b) {
    uint16_t result = 0;
    for(int i = 7; i >= 0; i--) {
        result = (uint16_t)((result << 1) ^ ((result >> 7) * 0x11D));
        if((b >> i) & 1u) result ^= a;
    }
    return (uint8_t)result;
}

/* Generator polynomial prod_{i=0}^{degree-1} (x - a^i), with a = 2.
 * Coefficients are stored highest power first, leading 1 omitted. */
static void kqr_rs_generator(uint8_t degree, uint8_t* gen) {
    memset(gen, 0, degree);
    gen[degree - 1] = 1;
    uint8_t root = 1;
    for(uint8_t i = 0; i < degree; i++) {
        for(uint8_t j = 0; j < degree; j++) {
            gen[j] = kqr_gf_mul(gen[j], root);
            if(j + 1 < degree) gen[j] ^= gen[j + 1];
        }
        root = kqr_gf_mul(root, 0x02);
    }
}

/* Remainder of data(x) * x^degree divided by the generator. */
static void kqr_rs_remainder(
    const uint8_t* data,
    uint8_t len,
    const uint8_t* gen,
    uint8_t degree,
    uint8_t* out) {
    memset(out, 0, degree);
    for(uint8_t i = 0; i < len; i++) {
        uint8_t factor = data[i] ^ out[0];
        memmove(out, out + 1, degree - 1);
        out[degree - 1] = 0;
        for(uint8_t j = 0; j < degree; j++) {
            out[j] ^= kqr_gf_mul(gen[j], factor);
        }
    }
}

/* ---- function patterns ---- */

static void kqr_draw_finder(KqrBuilder* b, int cx, int cy) {
    const int size = b->code->size;
    for(int dy = -4; dy <= 4; dy++) {
        for(int dx = -4; dx <= 4; dx++) {
            int x = cx + dx;
            int y = cy + dy;
            if(x < 0 || x >= size || y < 0 || y >= size) continue;
            int dist = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            if(ady > dist) dist = ady;
            /* Rings: 0..1 dark core, 2 light, 3 dark, 4 light separator. */
            kqr_set(b, x, y, dist != 2 && dist != 4, true);
        }
    }
}

static void kqr_draw_alignment(KqrBuilder* b, int cx, int cy) {
    for(int dy = -2; dy <= 2; dy++) {
        for(int dx = -2; dx <= 2; dx++) {
            int dist = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            if(ady > dist) dist = ady;
            kqr_set(b, cx + dx, cy + dy, dist != 1, true);
        }
    }
}

/* BCH(15,5) format word with generator 0x537, XOR mask 0x5412. */
static uint16_t kqr_format_bits(void) {
    uint32_t rem = KQR_FORMAT_DATA;
    for(int i = 0; i < 10; i++) {
        rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
    }
    return (uint16_t)(((KQR_FORMAT_DATA << 10) | (rem & 0x3FFu)) ^ 0x5412u);
}

static void kqr_draw_format(KqrBuilder* b) {
    const int size = b->code->size;
    const uint16_t bits = kqr_format_bits();
#define KQR_BIT(i) (((bits >> (i)) & 1u) != 0)
    /* First copy, around the top-left finder. */
    for(int i = 0; i <= 5; i++)
        kqr_set(b, 8, i, KQR_BIT(i), true);
    kqr_set(b, 8, 7, KQR_BIT(6), true);
    kqr_set(b, 8, 8, KQR_BIT(7), true);
    kqr_set(b, 7, 8, KQR_BIT(8), true);
    for(int i = 9; i < 15; i++)
        kqr_set(b, 14 - i, 8, KQR_BIT(i), true);
    /* Second copy, split between the top-right and bottom-left finders. */
    for(int i = 0; i < 8; i++)
        kqr_set(b, size - 1 - i, 8, KQR_BIT(i), true);
    for(int i = 8; i < 15; i++)
        kqr_set(b, 8, size - 15 + i, KQR_BIT(i), true);
#undef KQR_BIT
    /* The dark module is always dark. */
    kqr_set(b, 8, size - 8, true, true);
}

static void kqr_draw_function_patterns(KqrBuilder* b, uint8_t version) {
    const int size = b->code->size;
    /* Timing patterns on row 6 and column 6. */
    for(int i = 0; i < size; i++) {
        kqr_set(b, 6, i, i % 2 == 0, true);
        kqr_set(b, i, 6, i % 2 == 0, true);
    }
    kqr_draw_finder(b, 3, 3);
    kqr_draw_finder(b, size - 4, 3);
    kqr_draw_finder(b, 3, size - 4);
    /* Versions 2..6 have a single alignment pattern at (size-7, size-7). */
    if(version >= 2) kqr_draw_alignment(b, size - 7, size - 7);
    /* Versions under 7 carry no version information blocks. */
    kqr_draw_format(b);
}

/* ---- data ---- */

static void kqr_put_bits(uint8_t* buf, size_t* bit_len, uint32_t value, uint8_t count) {
    for(int i = count - 1; i >= 0; i--) {
        if((value >> i) & 1u) buf[*bit_len >> 3] |= (uint8_t)(0x80u >> (*bit_len & 7u));
        (*bit_len)++;
    }
}

/* Zig-zag placement of codewords from the bottom-right corner, two columns
 * at a time, skipping the vertical timing column, then mask 0. */
static void kqr_place_data(KqrBuilder* b, const uint8_t* codewords, size_t count) {
    const int size = b->code->size;
    const size_t total_bits = count * 8;
    size_t i = 0;
    for(int right = size - 1; right >= 1; right -= 2) {
        if(right == 6) right = 5;
        const bool upward = ((right + 1) & 2) == 0;
        for(int vert = 0; vert < size; vert++) {
            for(int j = 0; j < 2; j++) {
                const int x = right - j;
                const int y = upward ? size - 1 - vert : vert;
                if(kqr_is_function(b, x, y)) continue;
                bool dark = false;
                if(i < total_bits) {
                    dark = ((codewords[i >> 3] >> (7 - (i & 7u))) & 1u) != 0;
                    i++;
                }
                /* Remainder bits stay light before masking. Mask 0: (x + y) mod 2 == 0. */
                if(((x + y) & 1) == 0) dark = !dark;
                kqr_set(b, x, y, dark, false);
            }
        }
    }
}

bool kqr_encode(KqrCode* code, const uint8_t* data, size_t len) {
    memset(code, 0, sizeof(*code));

    uint8_t version = 0;
    for(uint8_t v = 1; v <= KQR_VERSION_MAX; v++) {
        /* 4-bit mode + 8-bit count + 8 bits per byte must fit the data codewords. */
        if(4 + 8 + 8 * len <= (size_t)kqr_data_codewords[v] * 8) {
            version = v;
            break;
        }
    }
    if(version == 0) return false;

    const uint8_t data_cw = kqr_data_codewords[version];
    const uint8_t ecc_cw = kqr_ecc_codewords[version];
    uint8_t codewords[KQR_CODEWORDS_MAX];
    memset(codewords, 0, sizeof(codewords));

    /* Byte mode segment, terminator, byte alignment, then pad codewords. */
    size_t bit_len = 0;
    const size_t capacity = (size_t)data_cw * 8;
    kqr_put_bits(codewords, &bit_len, 0x4, 4);
    kqr_put_bits(codewords, &bit_len, (uint32_t)len, 8);
    for(size_t i = 0; i < len; i++)
        kqr_put_bits(codewords, &bit_len, data[i], 8);
    size_t terminator = capacity - bit_len;
    if(terminator > 4) terminator = 4;
    bit_len += terminator;
    bit_len = (bit_len + 7) & ~(size_t)7;
    for(uint8_t pad = 0xEC; bit_len < capacity; pad ^= 0xEC ^ 0x11) {
        kqr_put_bits(codewords, &bit_len, pad, 8);
    }

    uint8_t gen[KQR_ECC_MAX];
    kqr_rs_generator(ecc_cw, gen);
    kqr_rs_remainder(codewords, data_cw, gen, ecc_cw, codewords + data_cw);

    KqrBuilder builder;
    memset(&builder, 0, sizeof(builder));
    builder.code = code;
    code->version = version;
    code->size = (uint8_t)(17 + 4 * version);
    kqr_draw_function_patterns(&builder, version);
    kqr_place_data(&builder, codewords, (size_t)data_cw + ecc_cw);
    return true;
}
