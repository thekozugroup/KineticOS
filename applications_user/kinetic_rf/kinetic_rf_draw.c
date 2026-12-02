// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait drawing. Clean-room implementation.
#include "kinetic_rf.h"

#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  Scan: format selector at y = 20 (60 x 14, rounded: it is a
 *                     control), status chip at y = 38, then the format's readout.
 *                     Locked and Captured: status chip at y = 20, then readout.
 *   Footer   112..127 12 px slots at y = 116: left x = 4 (sonic state),
 *                     center x = 26 (OK action), right x = 49 (Back)
 */
#define SCREEN_W       64
#define MARGIN         4
#define CONTENT_W      (SCREEN_W - 2 * MARGIN)
#define RIGHT_X        (SCREEN_W - MARGIN)
#define TITLE_Y        4
#define RULE_Y         15
#define CHIP_Y         20
#define CHIP2_Y        38 /* Status chip under the format selector. */
#define CHIP3_Y        57 /* Second stacked chip: CHIP2 bottom + 4 px. */
#define SEL_X          2
#define SEL_Y          20
#define SEL_W          60
#define SEL_H          14
#define SEL_TEXT_BASE  10
#define SEL_ARROW_IN   2 /* Arrow tip inset: 1 px clear of the frame. */
#define CHIP_H         15
#define CHIP_PAD       8
#define CHIP_LABEL_MAX 40
#define CHIP_TEXT_BASE 11
#define READ_Y         39
#define BODY_PITCH     12
#define HINT_Y         99
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

/* Sub-GHz scan: frequency row, then 24 bars of rise above the noise floor. */
#define FREQ_BASE    65
#define GRAPH_TOP    70
#define GRAPH_BOTTOM 94
#define GRAPH_H      (GRAPH_BOTTOM - GRAPH_TOP + 1)
#define RISE_HIGH    30.0f
#define RSSI_LOW     (-110.0f)
#define RSSI_HIGH    (-40.0f)

/* Infrared scan: listening rings, then one instruction line. */
#define IR_RING_Y 70
#define IR_TEXT_Y 87

/* NFC/RFID scan: two status lines under the stacked chips. */
#define FIELD_LINE_Y 76
#define FIELD_PITCH  11

/* Locked meter and pulse. */
#define METER_Y  51
#define METER_H  7
#define STATUS_Y 62
#define PULSE_X  32
#define PULSE_Y  83
#define PULSE_R  10

/* Captured action rows: 60 x 14 at x = 2, 15 px pitch. */
#define ROW_X         2
#define ROW_W         60
#define ROW_H         14
#define ROW_PITCH     15
#define ROW_Y         66
#define ROW_LABEL_X   6
#define ROW_TEXT_BASE 10
#define BANNER_Y      40

typedef enum {
    IconNone,
    IconBack,
    IconToggle,
    IconLock,
    IconOpen,
    IconSend,
    IconCheck,
    IconRescan,
    IconSoundOn,
    IconSoundOff,
} KrfIcon;

static const char* const format_labels[KrfFormatCount] = {"Sub-GHz", "Infrared", "NFC/RFID"};
static const char* const subghz_actions[KrfActionCount] = {"Emulate", "Save .sub", "Scan again"};
static const char* const ir_actions[KrfActionCount] = {"Send IR", "Save .ir", "Scan again"};

/* Index of the gesture hint to show, rotating every two seconds. */
static uint32_t hint_phase(uint32_t count) {
    return (furi_get_tick() / 2000U) % count;
}

/* ---- text fitting ---- */

/* Copies the longest prefix of `text` that fits `max_w` pixels in the current
 * font, cutting between letters, never through one. Returns chars consumed. */
static size_t
    fit_prefix(Canvas* canvas, const char* text, char* out, size_t out_size, int32_t max_w) {
    size_t len = strlen(text);
    if(len >= out_size) len = out_size - 1;
    while(len > 0) {
        memcpy(out, text, len);
        out[len] = '\0';
        if((int32_t)canvas_string_width(canvas, out) <= max_w) return len;
        len--;
    }
    out[0] = '\0';
    return 0;
}

static void format_mhz(char* out, size_t size, uint32_t frequency) {
    snprintf(
        out,
        size,
        "%lu.%02lu",
        (unsigned long)(frequency / 1000000UL),
        (unsigned long)((frequency / 10000UL) % 100UL));
}

static int32_t rssi_to_px(float rssi, int32_t span) {
    if(rssi <= RSSI_LOW) return 0;
    if(rssi >= RSSI_HIGH) return span;
    return (int32_t)((rssi - RSSI_LOW) * (float)span / (RSSI_HIGH - RSSI_LOW));
}

/* ---- shared pieces ---- */

static void draw_header(Canvas* canvas, const char* title) {
    char fitted[32];
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    /* A long protocol name drops to body type before it is ever clipped. */
    if((int32_t)canvas_string_width(canvas, title) > CONTENT_W)
        canvas_set_font(canvas, FontSecondary);
    fit_prefix(canvas, title, fitted, sizeof(fitted), CONTENT_W);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, fitted);
    canvas_draw_line(canvas, MARGIN, RULE_Y, RIGHT_X - 1, RULE_Y);
}

/* Square status chip, centered. Filled = active. Uses `fallback` when the
 * label would break the 40 px label budget. */
static void
    draw_chip_at(Canvas* canvas, int32_t y, const char* label, const char* fallback, bool filled) {
    canvas_set_font(canvas, FontSecondary);
    if(fallback && (int32_t)canvas_string_width(canvas, label) > CHIP_LABEL_MAX) {
        label = fallback;
    }
    int32_t width = (int32_t)canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(width > CONTENT_W) width = CONTENT_W;
    const int32_t x = (SCREEN_W - width) / 2;

    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_box(canvas, x, y, (size_t)width, CHIP_H);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, y, (size_t)width, CHIP_H);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, y + CHIP_TEXT_BASE, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_chip(Canvas* canvas, const char* label, const char* fallback, bool filled) {
    draw_chip_at(canvas, CHIP_Y, label, fallback, filled);
}

/* Format selector: a rounded control with arrows that name Left and Right. */
static void draw_selector(Canvas* canvas, KrfFormat format) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, SEL_X, SEL_Y, SEL_W, SEL_H, 3);
    const int32_t mid = SEL_Y + SEL_H / 2;
    const int32_t left = SEL_X + SEL_ARROW_IN;
    const int32_t right = SEL_X + SEL_W - 1 - SEL_ARROW_IN;
    for(int32_t i = 0; i < 3; i++) {
        canvas_draw_line(canvas, left + i, mid - i, left + i, mid + i);
        canvas_draw_line(canvas, right - i, mid - i, right - i, mid + i);
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        SCREEN_W / 2,
        SEL_Y + SEL_TEXT_BASE,
        AlignCenter,
        AlignBottom,
        format_labels[format % KrfFormatCount]);
}

/* Full-width square banner for a one-shot result. */
static void draw_banner(Canvas* canvas, int32_t y, const char* text) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, y, SCREEN_W, CHIP_H);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, y + CHIP_TEXT_BASE, AlignCenter, AlignBottom, text);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_hint_center(Canvas* canvas, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, text);
}

static void draw_hint(Canvas* canvas, const char* left, const char* right) {
    canvas_set_font(canvas, FontSecondary);
    if(left) canvas_draw_str_aligned(canvas, MARGIN, HINT_Y, AlignLeft, AlignTop, left);
    if(right) canvas_draw_str_aligned(canvas, RIGHT_X, HINT_Y, AlignRight, AlignTop, right);
}

static void draw_speaker(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_box(canvas, x + 1, y + 4, 3, 4);
    canvas_draw_line(canvas, x + 4, y + 4, x + 7, y + 1);
    canvas_draw_line(canvas, x + 7, y + 1, x + 7, y + 10);
    canvas_draw_line(canvas, x + 7, y + 10, x + 4, y + 7);
}

static void draw_icon(Canvas* canvas, int32_t x, int32_t y, KrfIcon icon) {
    canvas_set_color(canvas, ColorBlack);
    switch(icon) {
    case IconBack:
        /* Corner arrow: head at the left, hook down the right side. */
        canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
        canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
        canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
        canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
        canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
        break;
    case IconToggle:
        /* Up and down chevrons: OK flips between two values. */
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, x + 2, y + 4 + d, x + 5, y + 1 + d);
            canvas_draw_line(canvas, x + 6, y + 1 + d, x + 9, y + 4 + d);
            canvas_draw_line(canvas, x + 2, y + 7 - d, x + 5, y + 10 - d);
            canvas_draw_line(canvas, x + 6, y + 10 - d, x + 9, y + 7 - d);
        }
        break;
    case IconLock:
        /* Crosshair: lock on to the peak. */
        canvas_draw_circle(canvas, x + 6, y + 6, 4);
        canvas_draw_line(canvas, x + 6, y, x + 6, y + 2);
        canvas_draw_line(canvas, x + 6, y + 10, x + 6, y + 11);
        canvas_draw_line(canvas, x, y + 6, x + 2, y + 6);
        canvas_draw_line(canvas, x + 10, y + 6, x + 11, y + 6);
        canvas_draw_dot(canvas, x + 6, y + 6);
        break;
    case IconOpen:
        canvas_draw_line(canvas, x + 1, y + 6, x + 10, y + 6);
        canvas_draw_line(canvas, x + 10, y + 6, x + 6, y + 2);
        canvas_draw_line(canvas, x + 10, y + 6, x + 6, y + 10);
        break;
    case IconSend:
        /* Paper plane. */
        canvas_draw_line(canvas, x + 1, y + 1, x + 11, y + 6);
        canvas_draw_line(canvas, x + 11, y + 6, x + 1, y + 11);
        canvas_draw_line(canvas, x + 1, y + 11, x + 3, y + 6);
        canvas_draw_line(canvas, x + 3, y + 6, x + 1, y + 1);
        canvas_draw_line(canvas, x + 3, y + 6, x + 7, y + 6);
        break;
    case IconCheck:
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, x + 1, y + 6 + d, x + 4, y + 9 + d);
            canvas_draw_line(canvas, x + 4, y + 9 + d, x + 10, y + 3 + d);
        }
        break;
    case IconRescan:
        /* Circular arrow: listen again. */
        canvas_draw_circle(canvas, x + 6, y + 6, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x + 7, y + 1, 4, 4);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_line(canvas, x + 6, y + 2, x + 4, y);
        canvas_draw_line(canvas, x + 6, y + 2, x + 4, y + 4);
        break;
    case IconSoundOn:
        draw_speaker(canvas, x, y);
        canvas_draw_line(canvas, x + 9, y + 4, x + 9, y + 7);
        canvas_draw_line(canvas, x + 11, y + 2, x + 11, y + 9);
        break;
    case IconSoundOff:
        draw_speaker(canvas, x, y);
        canvas_draw_line(canvas, x + 8, y + 4, x + 11, y + 7);
        canvas_draw_line(canvas, x + 11, y + 4, x + 8, y + 7);
        break;
    case IconNone:
    default:
        break;
    }
}

/* Left slot shows the sonic state, a status, never an action. */
static void draw_footer(Canvas* canvas, const KineticRf* app, KrfIcon center) {
    draw_icon(canvas, ICON_LEFT_X, FOOTER_Y, app->sonic_on ? IconSoundOn : IconSoundOff);
    draw_icon(canvas, ICON_CENTER_X, FOOTER_Y, center);
    draw_icon(canvas, ICON_RIGHT_X, FOOTER_Y, IconBack);
}

/* ---- scan ---- */

static void draw_scan_subghz(Canvas* canvas, const KineticRf* app) {
    const uint32_t now = furi_get_tick();
    const bool signal = app->has_peak && (now - app->last_hit) <= KRF_SIGNAL_HOLD_MS;
    char text[24];

    if(app->notice[0]) {
        draw_banner(canvas, CHIP2_Y, app->notice);
    } else if(!app->device) {
        draw_chip_at(canvas, CHIP2_Y, "No radio", NULL, false);
    } else if(signal) {
        snprintf(text, sizeof(text), "%ld dBm", (long)app->peak_rssi);
        draw_chip_at(canvas, CHIP2_Y, text, NULL, true);
    } else {
        const bool learning = app->sweeps < KRF_LEARN_SWEEPS;
        draw_chip_at(canvas, CHIP2_Y, learning ? "Learning" : "Listening", NULL, false);
    }

    /* Latched peak frequency. */
    if(app->has_peak) {
        format_mhz(text, sizeof(text), app->peak_freq);
    } else {
        snprintf(text, sizeof(text), "---.--");
    }
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, FREQ_BASE, AlignLeft, AlignBottom, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, RIGHT_X, FREQ_BASE, AlignRight, AlignBottom, "MHz");

    /* Scrolling rise above the noise floor, oldest at the left. */
    for(int32_t i = 0; i < KRF_SPARK_BARS; i++) {
        float rise = app->spark[(app->spark_head + i) % KRF_SPARK_BARS];
        if(rise < 0.0f) rise = 0.0f;
        const int32_t x = MARGIN + (i * (CONTENT_W - 1)) / (KRF_SPARK_BARS - 1);
        int32_t h = rise >= RISE_HIGH ? GRAPH_H : (int32_t)(rise * (float)GRAPH_H / RISE_HIGH);
        if(h < 1) h = 1;
        canvas_draw_line(canvas, x, GRAPH_BOTTOM, x, GRAPH_BOTTOM - h + 1);
    }
    /* Squelch line: how far a signal must rise to count. */
    const int32_t thr_y =
        GRAPH_BOTTOM - (int32_t)((float)app->margin_db * (float)GRAPH_H / RISE_HIGH) + 1;
    for(int32_t x = MARGIN; x < RIGHT_X; x += 2) {
        canvas_draw_dot(canvas, x, thr_y);
    }

    switch(hint_phase(4)) {
    case 1:
        draw_hint_center(canvas, "Up Dn Band");
        break;
    case 2:
        draw_hint_center(canvas, "Hold U/D Sq");
        break;
    case 3:
        draw_hint_center(canvas, "Hold OK Snd");
        break;
    default:
        snprintf(text, sizeof(text), "Sq +%ld", (long)app->margin_db);
        draw_hint(canvas, text, kinetic_rf_band_label(app->band));
        break;
    }
}

static void draw_scan_ir(Canvas* canvas, const KineticRf* app) {
    if(app->notice[0]) {
        draw_banner(canvas, CHIP2_Y, app->notice);
    } else {
        draw_chip_at(canvas, CHIP2_Y, app->ir_busy ? "IR busy" : "Listening", NULL, false);
    }

    /* Rings ripple out from the receiver while it listens. */
    if(app->ir_running) {
        const int32_t phase = (int32_t)(app->frame % PULSE_R);
        canvas_draw_circle(canvas, SCREEN_W / 2, IR_RING_Y, phase + 1);
        canvas_draw_circle(canvas, SCREEN_W / 2, IR_RING_Y, ((phase + PULSE_R / 2) % PULSE_R) + 1);
    }
    canvas_draw_disc(canvas, SCREEN_W / 2, IR_RING_Y, 2);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, IR_TEXT_Y, AlignCenter, AlignTop, "Aim remote");
    draw_hint_center(canvas, hint_phase(2) ? "Hold OK Snd" : "OK Restart");
}

static void draw_scan_field(Canvas* canvas, const KineticRf* app) {
    char text[16];
    if(app->notice[0]) {
        draw_banner(canvas, CHIP2_Y, app->notice);
    } else {
        draw_chip_at(canvas, CHIP2_Y, "13.56 NFC", NULL, app->nfc_field);
    }
    draw_chip_at(canvas, CHIP3_Y, "125k RFID", NULL, app->rfid_field);

    const char* line1;
    const char* line2;
    if(app->nfc_field && app->rfid_field) {
        line1 = "Dual field";
        line2 = "found";
    } else if(app->nfc_field) {
        line1 = "NFC reader";
        line2 = "found";
    } else if(app->rfid_field) {
        line1 = "RFID reader";
        line2 = "found";
    } else if(!app->nfc_ready) {
        line1 = "NFC busy";
        line2 = "RFID only";
    } else {
        line1 = "Hold near";
        line2 = "a reader";
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, FIELD_LINE_Y, AlignCenter, AlignTop, line1);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, FIELD_LINE_Y + FIELD_PITCH, AlignCenter, AlignTop, line2);

    const unsigned long hits = app->field_hits > 9999U ? 9999UL : (unsigned long)app->field_hits;
    snprintf(text, sizeof(text), "Hits %lu", hits);
    draw_hint_center(canvas, text);
}

static void draw_scan(Canvas* canvas, const KineticRf* app) {
    draw_header(canvas, "Scan");
    draw_selector(canvas, app->format);

    KrfIcon center = IconNone;
    switch(app->format) {
    case KrfFormatInfrared:
        draw_scan_ir(canvas, app);
        center = IconRescan;
        break;
    case KrfFormatNfc:
        draw_scan_field(canvas, app);
        center = IconRescan;
        break;
    case KrfFormatSubGhz:
    default:
        draw_scan_subghz(canvas, app);
        center = app->device ? IconLock : IconNone;
        break;
    }
    draw_footer(canvas, app, center);
}

/* ---- locked ---- */

static void draw_pulse(Canvas* canvas, const KineticRf* app, bool hot) {
    if(app->captured) {
        canvas_draw_disc(canvas, PULSE_X, PULSE_Y, PULSE_R);
        canvas_set_color(canvas, ColorWhite);
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, PULSE_X - 5, PULSE_Y + d, PULSE_X - 2, PULSE_Y + 3 + d);
            canvas_draw_line(canvas, PULSE_X - 2, PULSE_Y + 3 + d, PULSE_X + 4, PULSE_Y - 3 + d);
        }
        canvas_set_color(canvas, ColorBlack);
        return;
    }
    /* Two rings ripple outward from the center. */
    const int32_t phase = (int32_t)(app->frame % PULSE_R);
    canvas_draw_circle(canvas, PULSE_X, PULSE_Y, phase + 1);
    canvas_draw_circle(canvas, PULSE_X, PULSE_Y, ((phase + PULSE_R / 2) % PULSE_R) + 1);
    canvas_draw_disc(canvas, PULSE_X, PULSE_Y, hot ? 3 : 1);
}

static void draw_locked(Canvas* canvas, const KineticRf* app) {
    char text[32];
    char mhz[12];
    const float threshold = app->lock_floor + (float)app->margin_db;
    const bool hot = !app->captured && app->rx_rssi >= threshold;

    draw_header(canvas, "Locked");
    format_mhz(mhz, sizeof(mhz), app->lock_freq);
    snprintf(text, sizeof(text), "%s M", mhz);
    draw_chip(canvas, text, mhz, true);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, MARGIN, READ_Y, AlignLeft, AlignTop, kinetic_rf_preset_label(app->preset));
    canvas_draw_str_aligned(
        canvas,
        RIGHT_X,
        READ_Y,
        AlignRight,
        AlignTop,
        app->capture_mode == KrfCaptureAuto ? "Auto" : "RAW");

    /* Live RSSI meter with the squelch as a tick above and below. */
    canvas_draw_frame(canvas, MARGIN, METER_Y, CONTENT_W, METER_H);
    const int32_t inner = CONTENT_W - 4;
    const int32_t fill = rssi_to_px(app->rx_rssi, inner);
    if(fill > 0) canvas_draw_box(canvas, MARGIN + 2, METER_Y + 2, (size_t)fill, METER_H - 4);
    const int32_t thr_x = MARGIN + 2 + rssi_to_px(threshold, inner);
    canvas_draw_line(canvas, thr_x, METER_Y - 2, thr_x, METER_Y - 1);
    canvas_draw_line(canvas, thr_x, METER_Y + METER_H, thr_x, METER_Y + METER_H + 1);

    char fitted[24];
    if(app->notice[0]) {
        fit_prefix(canvas, app->notice, fitted, sizeof(fitted), CONTENT_W);
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, STATUS_Y, AlignCenter, AlignTop, fitted);
    } else if(app->captured) {
        snprintf(text, sizeof(text), "Got %s", app->protocol_name[0] ? app->protocol_name : "it");
        /* "Got" drops away before a long protocol name is clipped. */
        const char* shown =
            (int32_t)canvas_string_width(canvas, text) > CONTENT_W ? app->protocol_name : text;
        fit_prefix(canvas, shown, fitted, sizeof(fitted), CONTENT_W);
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, STATUS_Y, AlignCenter, AlignTop, fitted);
    } else if(hot) {
        snprintf(text, sizeof(text), "Hearing %ld", (long)app->rx_rssi);
        fit_prefix(canvas, text, fitted, sizeof(fitted), CONTENT_W);
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, STATUS_Y, AlignCenter, AlignTop, fitted);
    } else {
        /* Fixed start so the dots grow without the word sliding. */
        const char* word = "Listening";
        const int32_t full_w = (int32_t)canvas_string_width(canvas, "Listening...");
        const int32_t x = (SCREEN_W - full_w) / 2;
        const uint32_t dots = (app->frame / 6) % 4;
        snprintf(text, sizeof(text), "%s%.*s", word, (int)dots, "...");
        canvas_draw_str_aligned(canvas, x, STATUS_Y, AlignLeft, AlignTop, text);
    }

    draw_pulse(canvas, app, hot);

    if(!app->captured) {
        static const char* const hints[] = {"< > Preset", "Up Dn Tune", "OK Mode", "Hold OK Snd"};
        draw_hint_center(canvas, hints[hint_phase(4)]);
    }
    draw_footer(canvas, app, app->captured ? IconOpen : IconToggle);
}

/* ---- captured ---- */

/* Wraps the decoded detail lines into at most two 56 px rows. */
static void draw_details(Canvas* canvas, const KineticRf* app) {
    char row[KRF_DETAIL_LEN];
    int32_t y = READ_Y;
    int32_t rows = 0;
    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < KRF_DETAIL_LINES && rows < 2; i++) {
        const char* text = app->detail[i];
        while(*text && rows < 2) {
            size_t used = fit_prefix(canvas, text, row, sizeof(row), CONTENT_W);
            if(used == 0) break;
            canvas_draw_str_aligned(canvas, MARGIN, y, AlignLeft, AlignTop, row);
            text += used;
            y += BODY_PITCH;
            rows++;
        }
    }
    if(rows == 0) {
        canvas_draw_str_aligned(canvas, MARGIN, y, AlignLeft, AlignTop, "No details");
    }
}

static void draw_captured(Canvas* canvas, const KineticRf* app) {
    char label[24];
    char fallback[24];
    char mhz[12];

    draw_header(canvas, app->protocol_name[0] ? app->protocol_name : "Signal");

    const bool ir = app->capture_format == KrfFormatInfrared;
    format_mhz(mhz, sizeof(mhz), app->lock_freq);
    if(ir) {
        snprintf(label, sizeof(label), "Infrared");
        snprintf(fallback, sizeof(fallback), "IR");
    } else if(app->capture_bits) {
        snprintf(label, sizeof(label), "%s %lub", mhz, (unsigned long)app->capture_bits);
        snprintf(
            fallback,
            sizeof(fallback),
            "%lu.%lu %lub",
            (unsigned long)(app->lock_freq / 1000000UL),
            (unsigned long)((app->lock_freq / 100000UL) % 10UL),
            (unsigned long)app->capture_bits);
    } else {
        snprintf(label, sizeof(label), "%s M", mhz);
        snprintf(fallback, sizeof(fallback), "%s", mhz);
    }
    draw_chip(canvas, label, fallback, true);

    if(app->notice[0]) {
        draw_banner(canvas, BANNER_Y, app->notice);
    } else {
        draw_details(canvas, app);
    }

    canvas_set_font(canvas, FontSecondary);
    for(int32_t i = 0; i < KrfActionCount; i++) {
        const int32_t y = ROW_Y + i * ROW_PITCH;
        const bool focused = (int32_t)app->action == i;
        canvas_set_color(canvas, ColorBlack);
        if(focused) {
            canvas_draw_rbox(canvas, ROW_X, y, ROW_W, ROW_H, 4);
            canvas_set_color(canvas, ColorWhite);
        }
        const char* row = ir ? ir_actions[i] : subghz_actions[i];
        if(i == KrfActionEmulate && !app->tx_allowed) row = "RX only";
        canvas_draw_str(canvas, ROW_LABEL_X, y + ROW_TEXT_BASE, row);
        canvas_set_color(canvas, ColorBlack);
    }

    KrfIcon center = IconNone;
    if(!app->tx_running) {
        switch(app->action) {
        case KrfActionEmulate:
            center = app->tx_allowed ? IconSend : IconNone;
            break;
        case KrfActionSave:
            center = IconCheck;
            break;
        case KrfActionScanAgain:
        default:
            center = IconRescan;
            break;
        }
    }
    draw_footer(canvas, app, center);
}

/* ---- entry ---- */

void kinetic_rf_draw(Canvas* canvas, KineticRf* app) {
    canvas_clear(canvas);
    switch(app->mode) {
    case KrfModeLocked:
        draw_locked(canvas, app);
        break;
    case KrfModeCaptured:
        draw_captured(canvas, app);
        break;
    case KrfModeScan:
    default:
        draw_scan(canvas, app);
        break;
    }
}
