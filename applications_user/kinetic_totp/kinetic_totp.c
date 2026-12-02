// SPDX-License-Identifier: GPL-3.0-only
// KineticOS 2FA Codes: portrait RFC 6238 TOTP viewer. Clean-room implementation.
#include "kinetic_totp_crypto.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>

#include <stdio.h>
#include <string.h>

#define KINETIC_TOTP_APPS_DATA  EXT_PATH("apps_data")
#define KINETIC_TOTP_DIR        EXT_PATH("apps_data/kinetic_totp")
#define KINETIC_TOTP_TOKENS     KINETIC_TOTP_DIR "/tokens.txt"
#define KINETIC_TOTP_TZ         KINETIC_TOTP_DIR "/tz.txt"
#define KINETIC_TOTP_MAX_TOKENS 32
#define KINETIC_TOTP_NAME_LEN   24
#define KINETIC_TOTP_KEY_MAX    KINETIC_SHA1_BLOCK_LEN
#define KINETIC_TOTP_DECODE_MAX 128 /* Longer secrets are pre-hashed, as HMAC does. */
#define KINETIC_TOTP_FILE_MAX   8192
#define KINETIC_TOTP_REFRESH_MS 100
#define KINETIC_TOTP_TZ_STEP    30
#define KINETIC_TOTP_TZ_MIN     (-12 * 60)
#define KINETIC_TOTP_TZ_MAX     (14 * 60)
#define KINETIC_TOTP_PERIOD_MS  (KINETIC_TOTP_PERIOD * 1000u)

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  account chip at y = 20, code as two FontBigNumbers rows
 *                     (y = 39, 58), progress bar at y = 77, seconds at y = 88,
 *                     UTC offset at y = 101
 *   Footer   112..127 12 px slots at y = 116: left x = 4 (position),
 *                     center x = 26 (OK action), right x = 49 (Back)
 */
#define SCREEN_W       64
#define MARGIN         4
#define CONTENT_W      (SCREEN_W - 2 * MARGIN)
#define TITLE_Y        4
#define RULE_Y         15
#define CHIP_Y         20
#define CHIP_H         15
#define CHIP_PAD       8
#define CHIP_LABEL_MAX (CONTENT_W - 2 * CHIP_PAD)
#define CHIP_TEXT_BASE 11
#define BIG_Y          39 /* Chip bottom + 4 px gap. */
#define BIG_H          15
#define GAP            4
#define BAR_Y          77 /* Second code row bottom + 4 px gap. */
#define BAR_H          7
#define SECONDS_Y      88
#define BODY_Y         43
#define BODY_PITCH     11
#define HINT_Y         101
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

typedef struct {
    char name[KINETIC_TOTP_NAME_LEN];
    uint8_t key[KINETIC_TOTP_KEY_MAX];
    uint8_t key_len;
} KineticTotpToken;

typedef enum {
    KineticTotpScreenEmpty,
    KineticTotpScreenCodes,
} KineticTotpScreen;

/* Everything the draw callback needs, small enough to copy under the lock. */
typedef struct {
    KineticTotpScreen screen;
    bool demo;
    char name[KINETIC_TOTP_NAME_LEN];
    char code_hi[4];
    char code_lo[4];
    uint32_t remaining_ms;
    uint16_t position; /* 1-based. */
    uint16_t total;
    int16_t tz_minutes;
} KineticTotpView;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    Storage* storage;
    FuriMessageQueue* queue;
    FuriMutex* mutex;

    KineticTotpToken* tokens; /* KINETIC_TOTP_MAX_TOKENS entries on the heap. */
    uint16_t count;
    uint16_t index;
    bool demo;
    int16_t tz_minutes; /* Local time minus UTC. */

    uint32_t last_rtc; /* RTC second seen last, for sub-second smoothing. */
    uint32_t rtc_tick; /* Tick when last_rtc began. */

    KineticTotpView view;
} KineticTotpApp;

/* RFC 6238 Appendix B secret "12345678901234567890". */
static const char kinetic_totp_demo_secret[] = "12345678901234567890";

/* ---- text helpers (no ctype: it is not exported to apps) ---- */

static bool is_blank(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

/* Trims in place; returns the new start. */
static char* trim(char* text) {
    while(*text && is_blank(*text)) text++;
    size_t len = strlen(text);
    while(len > 0 && is_blank(text[len - 1])) text[--len] = '\0';
    return text;
}

/* ---- storage ---- */

static void kinetic_totp_ensure_dir(Storage* storage) {
    storage_simply_mkdir(storage, KINETIC_TOTP_APPS_DATA);
    storage_simply_mkdir(storage, KINETIC_TOTP_DIR);
}

/* Reads up to `size - 1` bytes of a file into `buffer` and terminates it.
 * Returns false when the file is missing or unreadable. */
static bool kinetic_totp_read_file(Storage* storage, const char* path, char* buffer, size_t size) {
    bool ok = false;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t total = 0;
        while(total < size - 1) {
            size_t got = storage_file_read(file, buffer + total, size - 1 - total);
            if(got == 0) break;
            total += got;
        }
        buffer[total] = '\0';
        ok = true;
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

static void kinetic_totp_load_tz(KineticTotpApp* app) {
    char text[16];
    app->tz_minutes = 0;
    if(!kinetic_totp_read_file(app->storage, KINETIC_TOTP_TZ, text, sizeof(text))) return;

    char* cursor = trim(text);
    bool negative = false;
    if(*cursor == '-' || *cursor == '+') {
        negative = *cursor == '-';
        cursor++;
    }
    int32_t value = 0;
    size_t digits = 0;
    while(*cursor >= '0' && *cursor <= '9' && digits < 4) {
        value = value * 10 + (*cursor - '0');
        cursor++;
        digits++;
    }
    if(digits == 0) return;
    if(negative) value = -value;
    if(value < KINETIC_TOTP_TZ_MIN || value > KINETIC_TOTP_TZ_MAX) return;
    if(value % KINETIC_TOTP_TZ_STEP != 0) return;
    app->tz_minutes = (int16_t)value;
}

static void kinetic_totp_save_tz(KineticTotpApp* app) {
    char text[16];
    int len = snprintf(text, sizeof(text), "%d\n", (int)app->tz_minutes);
    if(len <= 0) return;
    kinetic_totp_ensure_dir(app->storage);
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, KINETIC_TOTP_TZ, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, text, (size_t)len);
    }
    storage_file_close(file);
    storage_file_free(file);
}

/* Parses one "Name:BASE32SECRET" line into the next free token slot. */
static void kinetic_totp_parse_line(KineticTotpApp* app, char* line) {
    line = trim(line);
    if(*line == '\0' || *line == '#') return;

    /* Split at the last colon: Base32 never contains one, names may. */
    char* colon = strrchr(line, ':');
    if(!colon) return;
    *colon = '\0';
    char* name = trim(line);
    char* secret = trim(colon + 1);

    uint8_t decoded[KINETIC_TOTP_DECODE_MAX];
    size_t decoded_len = kinetic_base32_decode(secret, strlen(secret), decoded, sizeof(decoded));
    if(decoded_len == 0) return;

    KineticTotpToken* token = &app->tokens[app->count];
    memset(token, 0, sizeof(*token));
    if(decoded_len > KINETIC_TOTP_KEY_MAX) {
        /* HMAC replaces an over-long key with its hash; doing it once here is equivalent. */
        kinetic_sha1(decoded, decoded_len, token->key);
        token->key_len = KINETIC_SHA1_DIGEST_LEN;
    } else {
        memcpy(token->key, decoded, decoded_len);
        token->key_len = (uint8_t)decoded_len;
    }
    memset(decoded, 0, sizeof(decoded));

    if(*name) {
        strncpy(token->name, name, sizeof(token->name) - 1);
    } else {
        snprintf(token->name, sizeof(token->name), "Token %u", (unsigned)(app->count + 1) % 100u);
    }
    app->count++;
}

static void kinetic_totp_load_tokens(KineticTotpApp* app) {
    memset(app->tokens, 0, sizeof(KineticTotpToken) * KINETIC_TOTP_MAX_TOKENS);
    app->count = 0;

    char* buffer = malloc(KINETIC_TOTP_FILE_MAX);
    if(kinetic_totp_read_file(app->storage, KINETIC_TOTP_TOKENS, buffer, KINETIC_TOTP_FILE_MAX)) {
        char* line = buffer;
        while(line && *line && app->count < KINETIC_TOTP_MAX_TOKENS) {
            char* next = strchr(line, '\n');
            if(next) *next++ = '\0';
            kinetic_totp_parse_line(app, line);
            line = next;
        }
    }
    memset(buffer, 0, KINETIC_TOTP_FILE_MAX);
    free(buffer);

    if(app->index >= app->count) app->index = 0;
}

/* ---- time and view model ---- */

static uint32_t kinetic_ticks_to_ms(uint32_t ticks) {
    uint32_t freq = furi_kernel_get_tick_frequency();
    if(freq == 0) return ticks;
    if(ticks / freq >= 1) return 1000;
    return (ticks * 1000u) / freq;
}

static void kinetic_totp_refresh(KineticTotpApp* app) {
    KineticTotpView* view = &app->view;
    view->tz_minutes = app->tz_minutes;
    view->demo = app->demo;

    const KineticTotpToken* token = NULL;
    KineticTotpToken demo_token;
    if(app->demo) {
        memset(&demo_token, 0, sizeof(demo_token));
        strncpy(demo_token.name, "Demo", sizeof(demo_token.name) - 1);
        memcpy(demo_token.key, kinetic_totp_demo_secret, sizeof(kinetic_totp_demo_secret) - 1);
        demo_token.key_len = sizeof(kinetic_totp_demo_secret) - 1;
        token = &demo_token;
        view->position = 1;
        view->total = 1;
    } else if(app->count > 0) {
        token = &app->tokens[app->index];
        view->position = (uint16_t)(app->index + 1);
        view->total = app->count;
    }

    if(!token) {
        view->screen = KineticTotpScreenEmpty;
        return;
    }
    view->screen = KineticTotpScreenCodes;

    /* The Flipper RTC keeps local time; subtract the offset to get UTC. */
    const uint32_t rtc = furi_hal_rtc_get_timestamp();
    const uint32_t now_tick = furi_get_tick();
    if(rtc != app->last_rtc) {
        app->last_rtc = rtc;
        app->rtc_tick = now_tick;
    }
    uint32_t sub_ms = kinetic_ticks_to_ms(now_tick - app->rtc_tick);
    if(sub_ms > 999) sub_ms = 999;

    int64_t utc_signed = (int64_t)rtc - (int64_t)app->tz_minutes * 60;
    if(utc_signed < 0) utc_signed = 0;
    if(utc_signed > (int64_t)UINT32_MAX) utc_signed = UINT32_MAX;
    const uint32_t utc = (uint32_t)utc_signed;

    const uint32_t code = kinetic_totp_code(token->key, token->key_len, utc);
    snprintf(view->code_hi, sizeof(view->code_hi), "%03u", (unsigned)((code / 1000u) % 1000u));
    snprintf(view->code_lo, sizeof(view->code_lo), "%03u", (unsigned)(code % 1000u));

    const uint32_t left_s = KINETIC_TOTP_PERIOD - (utc % KINETIC_TOTP_PERIOD);
    view->remaining_ms = left_s * 1000u - sub_ms;

    strncpy(view->name, token->name, sizeof(view->name) - 1);
    view->name[sizeof(view->name) - 1] = '\0';
    if(app->demo) memset(&demo_token, 0, sizeof(demo_token));
}

/* ---- drawing ---- */

static void draw_header(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, "2FA Codes");
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);
}

/* Square status chip, centered. The label is shortened by whole letters to fit. */
static void draw_chip(Canvas* canvas, const char* text, bool filled) {
    char label[KINETIC_TOTP_NAME_LEN];
    strncpy(label, text, sizeof(label) - 1);
    label[sizeof(label) - 1] = '\0';

    canvas_set_font(canvas, FontSecondary);
    size_t len = strlen(label);
    while(len > 1 && canvas_string_width(canvas, label) > CHIP_LABEL_MAX) {
        label[--len] = '\0';
    }

    int32_t width = (int32_t)canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(width > CONTENT_W) width = CONTENT_W;
    int32_t x = (SCREEN_W - width) / 2;

    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_box(canvas, x, CHIP_Y, (size_t)width, CHIP_H);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, CHIP_Y, (size_t)width, CHIP_H);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, CHIP_Y + CHIP_TEXT_BASE, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_bitmap12(Canvas* canvas, int32_t x, int32_t y, const char* const rows[12]) {
    for(int32_t r = 0; r < 12; r++) {
        for(int32_t c = 0; c < 12 && rows[r][c]; c++) {
            if(rows[r][c] == '#') canvas_draw_dot(canvas, x + c, y + r);
        }
    }
}

static void draw_icon_reload(Canvas* canvas, int32_t x, int32_t y) {
    /* Circular arrows: OK reads tokens.txt again. */
    static const char* const rows[12] = {
        "............",
        "....####....",
        "...#....#.#.",
        "..#......##.",
        "..#.....###.",
        "..#.........",
        ".........#..",
        ".###.....#..",
        ".##......#..",
        ".#.#....#...",
        "....####....",
        "............",
    };
    draw_bitmap12(canvas, x, y, rows);
}

static void draw_icon_cross(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x + 2, y + 2, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 2, x + 2, y + 9);
}

static void draw_icon_open(Canvas* canvas, int32_t x, int32_t y) {
    /* Right arrow. */
    canvas_draw_line(canvas, x + 2, y + 5, x + 9, y + 5);
    canvas_draw_line(canvas, x + 2, y + 6, x + 9, y + 6);
    canvas_draw_line(canvas, x + 6, y + 2, x + 9, y + 5);
    canvas_draw_line(canvas, x + 6, y + 9, x + 9, y + 6);
}

static void draw_icon_back(Canvas* canvas, int32_t x, int32_t y) {
    /* Corner arrow: head at the left, hook down the right side. */
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

static void draw_empty(Canvas* canvas) {
    draw_chip(canvas, "No tokens", false);

    static const char* const lines[] = {
        "Put tokens.txt",
        "in apps_data/",
        "kinetic_totp",
        "One per line:",
        "Name:SECRET",
    };
    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < COUNT_OF(lines); i++) {
        canvas_draw_str_aligned(
            canvas, SCREEN_W / 2, BODY_Y + (int32_t)i * BODY_PITCH, AlignCenter, AlignTop, lines[i]);
    }
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, "OK Try demo");

    draw_icon_open(canvas, ICON_CENTER_X, FOOTER_Y);
    draw_icon_back(canvas, ICON_RIGHT_X, FOOTER_Y);
}

static void draw_codes(Canvas* canvas, const KineticTotpView* view) {
    draw_chip(canvas, view->name, view->demo);

    /* Six digits are wider than the column in FontBigNumbers, so stack 3 + 3. */
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, view->code_hi);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, BIG_Y + BIG_H + GAP, AlignCenter, AlignTop, view->code_lo);

    /* Countdown bar: the fill shrinks smoothly over the 30 s window. */
    canvas_draw_frame(canvas, MARGIN, BAR_Y, CONTENT_W, BAR_H);
    uint32_t remaining = view->remaining_ms;
    if(remaining > KINETIC_TOTP_PERIOD_MS) remaining = KINETIC_TOTP_PERIOD_MS;
    const uint32_t inner_w = CONTENT_W - 4;
    const uint32_t fill = (inner_w * remaining + KINETIC_TOTP_PERIOD_MS / 2) / KINETIC_TOTP_PERIOD_MS;
    if(fill > 0) canvas_draw_box(canvas, MARGIN + 2, BAR_Y + 2, fill, BAR_H - 4);

    char seconds[8];
    snprintf(seconds, sizeof(seconds), "%us", (unsigned)((remaining + 999u) / 1000u) % 100u);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, SECONDS_Y, AlignCenter, AlignTop, seconds);

    char zone[16];
    const int32_t tz = view->tz_minutes;
    const unsigned tz_abs = (unsigned)(tz < 0 ? -tz : tz);
    snprintf(
        zone,
        sizeof(zone),
        "UTC%c%u:%02u",
        tz < 0 ? '-' : '+',
        (tz_abs / 60u) % 100u,
        tz_abs % 60u);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, zone);

    char position[12];
    snprintf(
        position,
        sizeof(position),
        "%u/%u",
        (unsigned)(view->position % 100u),
        (unsigned)(view->total % 100u));
    canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, position);

    if(view->demo) {
        draw_icon_cross(canvas, ICON_CENTER_X, FOOTER_Y);
    } else {
        draw_icon_reload(canvas, ICON_CENTER_X, FOOTER_Y);
    }
    draw_icon_back(canvas, ICON_RIGHT_X, FOOTER_Y);
}

static void kinetic_totp_draw_callback(Canvas* canvas, void* context) {
    KineticTotpApp* app = context;
    KineticTotpView view;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    view = app->view;
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    draw_header(canvas);
    if(view.screen == KineticTotpScreenCodes) {
        draw_codes(canvas, &view);
    } else {
        draw_empty(canvas);
    }
}

static void kinetic_totp_input_callback(InputEvent* event, void* context) {
    KineticTotpApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- input (state locked by the caller) ---- */

/* Returns true when the app should exit. */
static bool kinetic_totp_handle_input(KineticTotpApp* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(press && event->key == InputKeyBack) return true;

    const bool showing_codes = app->demo || app->count > 0;

    if(press && event->key == InputKeyOk) {
        if(showing_codes && !app->demo) {
            kinetic_totp_load_tokens(app); /* Pick up edits made on the SD card. */
        } else if(app->demo) {
            app->demo = false;
            kinetic_totp_load_tokens(app);
        } else {
            kinetic_totp_load_tokens(app);
            if(app->count == 0) app->demo = true;
        }
        return false;
    }

    if(!showing_codes || !step) return false;

    if(!app->demo && app->count > 0) {
        if(event->key == InputKeyUp) {
            app->index = app->index == 0 ? (uint16_t)(app->count - 1) : (uint16_t)(app->index - 1);
        } else if(event->key == InputKeyDown) {
            app->index = (uint16_t)((app->index + 1) % app->count);
        }
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        int32_t tz = app->tz_minutes +
                     (event->key == InputKeyRight ? KINETIC_TOTP_TZ_STEP : -KINETIC_TOTP_TZ_STEP);
        if(tz < KINETIC_TOTP_TZ_MIN) tz = KINETIC_TOTP_TZ_MIN;
        if(tz > KINETIC_TOTP_TZ_MAX) tz = KINETIC_TOTP_TZ_MAX;
        if(tz != app->tz_minutes) {
            app->tz_minutes = (int16_t)tz;
            kinetic_totp_save_tz(app);
        }
    }
    return false;
}

/* ---- entry point ---- */

int32_t kinetic_totp_app(void* p) {
    UNUSED(p);
    KineticTotpApp* app = malloc(sizeof(KineticTotpApp));
    memset(app, 0, sizeof(*app));
    app->tokens = malloc(sizeof(KineticTotpToken) * KINETIC_TOTP_MAX_TOKENS);

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->storage = furi_record_open(RECORD_STORAGE);
    kinetic_totp_ensure_dir(app->storage);
    kinetic_totp_load_tz(app);
    kinetic_totp_load_tokens(app);
    kinetic_totp_refresh(app);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_totp_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_totp_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        const bool got =
            furi_message_queue_get(app->queue, &event, KINETIC_TOTP_REFRESH_MS) == FuriStatusOk;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(got) exit = kinetic_totp_handle_input(app, &event);
        kinetic_totp_refresh(app);
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);

    /* Wipe secrets before returning the memory. */
    memset(app->tokens, 0, sizeof(KineticTotpToken) * KINETIC_TOTP_MAX_TOKENS);
    free(app->tokens);
    memset(app, 0, sizeof(*app));
    free(app);
    return 0;
}
