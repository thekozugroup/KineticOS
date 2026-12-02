// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Clock: portrait clock and stopwatch. Clean-room implementation.
#include "kinetic_clock.h"

#include <datetime/datetime.h>
#include <furi_hal_rtc.h>
#include <gui/canvas.h>
#include <stdio.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  status chip at y = 20 (15 px), big numerals from y = 39
 *   Footer   112..127 12 px slots at y = 116: left x = 4 (mode position),
 *                     center x = 26 (OK action), right x = 49 (Back)
 */
#define SCREEN_W        64
#define MARGIN          4
#define CONTENT_W       (SCREEN_W - 2 * MARGIN)
#define TITLE_Y         4
#define RULE_Y          15
#define CHIP_Y          20
#define CHIP_H          15
#define CHIP_PAD        8
#define CHIP_TEXT_BASE  11 /* Baseline inside the chip: 4 px clear above and below. */
#define BIG_Y           39 /* Chip bottom + 4 px gap. */
#define BIG_H           15 /* FontBigNumbers glyph height. */
#define GAP             4
#define BODY_PITCH      12 /* FontSecondary line + 4 px gap. */
#define HINT_Y          101
#define FOOTER_Y        116
#define ICON_LEFT_X     4
#define ICON_CENTER_X   26
#define ICON_RIGHT_X    49

typedef enum {
    IconNone,
    IconToggle,
    IconPlay,
    IconPause,
    IconBack,
} FooterIcon;

static const char* const weekday_names[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const char* const month_names[12] =
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* ---- shared pieces ---- */

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, title);
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);
}

/* Square status chip, centered in the content column. Filled = active. */
static void draw_chip(Canvas* canvas, const char* label, bool filled) {
    canvas_set_font(canvas, FontSecondary);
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

static void draw_icon(Canvas* canvas, int32_t x, int32_t y, FooterIcon icon) {
    switch(icon) {
    case IconToggle:
        /* Up and down chevrons: OK flips between two values. */
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, x + 2, y + 4 + d, x + 5, y + 1 + d);
            canvas_draw_line(canvas, x + 6, y + 1 + d, x + 9, y + 4 + d);
            canvas_draw_line(canvas, x + 2, y + 7 - d, x + 5, y + 10 - d);
            canvas_draw_line(canvas, x + 6, y + 10 - d, x + 9, y + 7 - d);
        }
        break;
    case IconPlay:
        for(int32_t i = 0; i < 5; i++) {
            canvas_draw_line(canvas, x + 3 + i, y + 1 + i, x + 3 + i, y + 10 - i);
        }
        break;
    case IconPause:
        canvas_draw_box(canvas, x + 3, y + 2, 2, 8);
        canvas_draw_box(canvas, x + 7, y + 2, 2, 8);
        break;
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
    case IconNone:
    default:
        break;
    }
}

static void draw_footer(Canvas* canvas, KineticClockMode mode, FooterIcon center) {
    char position[8];
    snprintf(
        position,
        sizeof(position),
        "%u/%u",
        (unsigned)((mode % KineticClockModeCount) + 1),
        (unsigned)KineticClockModeCount);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, position);
    draw_icon(canvas, ICON_CENTER_X, FOOTER_Y, center);
    draw_icon(canvas, ICON_RIGHT_X, FOOTER_Y, IconBack);
}

/* One line of body text above the footer, for gestures without an icon. */
static void draw_hint(Canvas* canvas, const char* hint) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, hint);
}

/* Draws two big-number groups as "a:b" on one line when it fits the 56 px
 * column, otherwise stacks `a` above `b` (UI Kit rule for wide times).
 * `inline_small`, when set, is drawn in FontSecondary on b's baseline.
 * Returns the top y of the next free row. */
static int32_t draw_big_pair(
    Canvas* canvas,
    const char* a,
    const char* b,
    const char* inline_small) {
    char joined[16];
    snprintf(joined, sizeof(joined), "%s:%s", a, b);

    canvas_set_font(canvas, FontBigNumbers);
    if(canvas_string_width(canvas, joined) <= CONTENT_W && !inline_small) {
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, joined);
        return BIG_Y + BIG_H + GAP;
    }
    if(canvas_string_width(canvas, joined) <= CONTENT_W) {
        /* Fits, but the small part goes beneath, so it never crowds the line. */
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, joined);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, SCREEN_W / 2, BIG_Y + BIG_H + GAP, AlignCenter, AlignTop, inline_small);
        return BIG_Y + BIG_H + GAP + BODY_PITCH;
    }

    const int32_t second_y = BIG_Y + BIG_H + GAP;
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, a);
    if(!inline_small) {
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, second_y, AlignCenter, AlignTop, b);
    } else {
        int32_t b_w = canvas_string_width(canvas, b);
        canvas_set_font(canvas, FontSecondary);
        int32_t s_w = canvas_string_width(canvas, inline_small);
        int32_t x = (SCREEN_W - (b_w + 1 + s_w)) / 2;
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str_aligned(canvas, x, second_y, AlignLeft, AlignTop, b);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, x + b_w + 1, second_y + BIG_H, inline_small);
    }
    return second_y + BIG_H + GAP;
}

/* ---- clock ---- */

static void draw_clock(Canvas* canvas, const KineticClockState* state) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    const LocaleTimeFormat format = kinetic_clock_time_format(state);
    const bool twelve = format == LocaleTimeFormat12h;

    draw_header(canvas, "Clock");
    draw_chip(canvas, twelve ? "12H" : "24H", state->format_override);

    char hours[4];
    char minutes[4];
    unsigned hour = now.hour % 24;
    if(twelve) {
        unsigned hour12 = hour % 12;
        snprintf(hours, sizeof(hours), "%u", hour12 == 0 ? 12u : hour12);
    } else {
        snprintf(hours, sizeof(hours), "%02u", hour);
    }
    snprintf(minutes, sizeof(minutes), "%02u", (unsigned)(now.minute % 60));
    int32_t y = draw_big_pair(canvas, hours, minutes, NULL);

    char seconds[12];
    if(twelve) {
        snprintf(
            seconds, sizeof(seconds), ":%02u %s", (unsigned)(now.second % 60), hour < 12 ? "AM" : "PM");
    } else {
        snprintf(seconds, sizeof(seconds), ":%02u", (unsigned)(now.second % 60));
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, seconds);
    y += BODY_PITCH;

    char date[16];
    if(now.weekday >= 1 && now.weekday <= 7 && now.month >= 1 && now.month <= 12) {
        snprintf(
            date,
            sizeof(date),
            "%s %02u %s",
            weekday_names[now.weekday - 1],
            (unsigned)(now.day % 32),
            month_names[now.month - 1]);
    } else {
        snprintf(date, sizeof(date), "--");
    }
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, date);

    draw_footer(canvas, state->mode, IconToggle);
}

/* ---- stopwatch ---- */

/* Lap length as MM:SS.d, or H:MM:SS from one hour up. */
static void format_lap(char* out, size_t size, uint32_t ms) {
    unsigned tenths = (unsigned)((ms / 100) % 10);
    unsigned secs = (unsigned)((ms / 1000) % 60);
    unsigned mins = (unsigned)((ms / 60000) % 60);
    unsigned hours = (unsigned)((ms / 3600000) % 100);
    if(hours) {
        snprintf(out, size, "%u:%02u:%02u", hours, mins, secs);
    } else {
        snprintf(out, size, "%02u:%02u.%u", mins, secs, tenths);
    }
}

static void draw_lap_row(Canvas* canvas, int32_t y, uint32_t number, uint32_t ms) {
    char label[8];
    char value[16];
    snprintf(label, sizeof(label), "#%u", (unsigned)(number % 1000));
    format_lap(value, sizeof(value), ms);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, MARGIN, y, AlignLeft, AlignTop, label);
    canvas_draw_str_aligned(canvas, SCREEN_W - MARGIN, y, AlignRight, AlignTop, value);
}

static void draw_stopwatch(Canvas* canvas, const KineticClockState* state) {
    const KineticStopwatch* stopwatch = &state->stopwatch;
    const uint32_t elapsed = kinetic_stopwatch_elapsed_ms(stopwatch);
    const bool fresh = !stopwatch->running && elapsed == 0 && stopwatch->lap_count == 0;

    draw_header(canvas, "Stopwatch");
    draw_chip(
        canvas, stopwatch->running ? "RUN" : (fresh ? "READY" : "PAUSED"), stopwatch->running);

    unsigned tenths = (unsigned)((elapsed / 100) % 10);
    unsigned secs = (unsigned)((elapsed / 1000) % 60);
    unsigned mins = (unsigned)((elapsed / 60000) % 60);
    unsigned hours = (unsigned)((elapsed / 3600000) % 100);

    char big_a[4];
    char big_b[4];
    char small[8];
    if(hours) {
        /* From one hour: HH:MM big, seconds small. */
        snprintf(big_a, sizeof(big_a), "%02u", hours);
        snprintf(big_b, sizeof(big_b), "%02u", mins);
        snprintf(small, sizeof(small), ":%02u", secs);
    } else {
        snprintf(big_a, sizeof(big_a), "%02u", mins);
        snprintf(big_b, sizeof(big_b), "%02u", secs);
        snprintf(small, sizeof(small), ".%u", tenths);
    }
    int32_t y = draw_big_pair(canvas, big_a, big_b, small);

    /* Last two laps, newest first, 4 px apart. */
    uint32_t shown = stopwatch->lap_count < KINETIC_CLOCK_LAPS_SHOWN ? stopwatch->lap_count :
                                                                        KINETIC_CLOCK_LAPS_SHOWN;
    for(uint32_t i = 0; i < shown; i++) {
        draw_lap_row(canvas, y, stopwatch->lap_count - i, stopwatch->laps_ms[i]);
        y += BODY_PITCH;
    }

    if(stopwatch->running) {
        draw_hint(canvas, "Up Lap");
    } else if(!fresh) {
        draw_hint(canvas, "Down Reset");
    }

    draw_footer(canvas, state->mode, stopwatch->running ? IconPause : IconPlay);
}

/* ---- entry ---- */

void kinetic_clock_draw(Canvas* canvas, const KineticClockState* state) {
    canvas_clear(canvas);
    if(state->mode == KineticClockModeStopwatch) {
        draw_stopwatch(canvas, state);
    } else {
        draw_clock(canvas, state);
    }
}
