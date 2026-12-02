// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait drawing. Clean-room implementation.
#include "kinetic_rf.h"

#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  status chip at y = 20 (15 px), then the stage's readout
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

/* Scan chart: 24 bars between x = 4 and x = 59. */
#define GRAPH_TOP    64
#define GRAPH_BOTTOM 93
#define GRAPH_H      (GRAPH_BOTTOM - GRAPH_TOP + 1)
#define RSSI_LOW     (-110.0f)
#define RSSI_HIGH    (-40.0f)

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

static const char* const action_labels[KrfActionCount] = {"Emulate", "Save .sub", "Scan again"};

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
    fit_prefix(canvas, title, fitted, sizeof(fitted), CONTENT_W);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, fitted);
    canvas_draw_line(canvas, MARGIN, RULE_Y, RIGHT_X - 1, RULE_Y);
}

/* Square status chip, centered. Filled = active. Uses `fallback` when the
 * label would break the 40 px label budget. */
static void draw_chip(Canvas* canvas, const char* label, const char* fallback, bool filled) {
    canvas_set_font(canvas, FontSecondary);
    if(fallback && (int32_t)canvas_string_width(canvas, label) > CHIP_LABEL_MAX) {
        label = fallback;
    }
    int32_t width = (int32_t)canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(width > CONTENT_W) width = CONTENT_W;
    const int32_t x = (SCREEN_W - width) / 2;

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

static void draw_scan(Canvas* canvas, const KineticRf* app) {
    const uint32_t now = furi_get_tick();
    const bool signal = app->has_peak && (now - app->last_hit) <= KRF_SIGNAL_HOLD_MS;
    char text[24];

    draw_header(canvas, "Scan");
    if(!app->device) {
        draw_chip(canvas, "No radio", NULL, false);
    } else {
        draw_chip(canvas, signal ? "Signal" : "Scanning", NULL, signal);
    }

    /* Latched peak: frequency large, strength small. */
    if(app->has_peak) {
        format_mhz(text, sizeof(text), app->peak_freq);
    } else {
        snprintf(text, sizeof(text), "---.--");
    }
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, READ_Y + 9, AlignLeft, AlignBottom, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, RIGHT_X, READ_Y + 9, AlignRight, AlignBottom, "MHz");

    canvas_draw_str_aligned(canvas, MARGIN, READ_Y + 13, AlignLeft, AlignTop, "Peak");
    if(app->has_peak) {
        snprintf(text, sizeof(text), "%ld dBm", (long)app->peak_rssi);
    } else {
        snprintf(text, sizeof(text), "-- dBm");
    }
    canvas_draw_str_aligned(canvas, RIGHT_X, READ_Y + 13, AlignRight, AlignTop, text);

    /* Scrolling sweep history, oldest at the left. */
    for(int32_t i = 0; i < KRF_SPARK_BARS; i++) {
        const float rssi = app->spark[(app->spark_head + i) % KRF_SPARK_BARS];
        const int32_t x = MARGIN + (i * (CONTENT_W - 1)) / (KRF_SPARK_BARS - 1);
        int32_t h = rssi_to_px(rssi, GRAPH_H);
        if(h < 1) h = 1;
        canvas_draw_line(canvas, x, GRAPH_BOTTOM, x, GRAPH_BOTTOM - h + 1);
    }
    /* Squelch marker: dotted line across the chart. */
    const int32_t thr_y = GRAPH_BOTTOM - rssi_to_px((float)app->threshold_dbm, GRAPH_H) + 1;
    for(int32_t x = MARGIN; x < RIGHT_X; x += 2) {
        canvas_draw_dot(canvas, x, thr_y);
    }

    snprintf(text, sizeof(text), "Sq %ld", (long)app->threshold_dbm);
    draw_hint(canvas, text, kinetic_rf_band_label(app->band));

    draw_footer(canvas, app, app->device ? IconLock : IconNone);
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
    const bool hot = !app->captured && app->rx_rssi >= (float)app->threshold_dbm;

    draw_header(canvas, "Locked");
    format_mhz(mhz, sizeof(mhz), app->lock_freq);
    snprintf(text, sizeof(text), "%s M", mhz);
    draw_chip(canvas, text, mhz, true);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, MARGIN, READ_Y, AlignLeft, AlignTop, kinetic_rf_preset_label(app->preset));
    snprintf(text, sizeof(text), "%ld", (long)app->rx_rssi);
    canvas_draw_str_aligned(canvas, RIGHT_X, READ_Y, AlignRight, AlignTop, text);

    /* Live RSSI meter with the squelch as a tick above and below. */
    canvas_draw_frame(canvas, MARGIN, METER_Y, CONTENT_W, METER_H);
    const int32_t inner = CONTENT_W - 4;
    const int32_t fill = rssi_to_px(app->rx_rssi, inner);
    if(fill > 0) canvas_draw_box(canvas, MARGIN + 2, METER_Y + 2, (size_t)fill, METER_H - 4);
    const int32_t thr_x = MARGIN + 2 + rssi_to_px((float)app->threshold_dbm, inner);
    canvas_draw_line(canvas, thr_x, METER_Y - 2, thr_x, METER_Y - 1);
    canvas_draw_line(canvas, thr_x, METER_Y + METER_H, thr_x, METER_Y + METER_H + 1);

    if(app->captured) {
        char fitted[24];
        snprintf(text, sizeof(text), "Got %s", app->protocol_name[0] ? app->protocol_name : "it");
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
        /* One gesture line at a time, alternating every two seconds. */
        const bool tune = ((app->frame * 40U) / 2000U) % 2U;
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            SCREEN_W / 2,
            HINT_Y,
            AlignCenter,
            AlignTop,
            tune ? "Up Dn Tune" : "< > Preset");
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

    format_mhz(mhz, sizeof(mhz), app->lock_freq);
    if(app->capture_bits) {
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
        canvas_draw_str(canvas, ROW_LABEL_X, y + ROW_TEXT_BASE, action_labels[i]);
        canvas_set_color(canvas, ColorBlack);
    }

    KrfIcon center = IconNone;
    if(!app->tx_running) {
        switch(app->action) {
        case KrfActionEmulate:
            center = IconSend;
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
