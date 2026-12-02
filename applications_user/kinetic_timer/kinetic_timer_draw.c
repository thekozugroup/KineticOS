// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Timer: portrait countdown and metronome. Clean-room implementation.
#include "kinetic_timer.h"

#include <gui/canvas.h>
#include <stdio.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  status chip at y = 20 (15 px), big numerals from y = 39
 *   Footer   112..127 12 px slots at y = 116: left x = 4 (mode position),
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
#define CHIP_TEXT_BASE 11 /* Baseline inside the chip: 4 px clear above and below. */
#define BIG_Y          39 /* Chip bottom + 4 px gap. */
#define BIG_H          15 /* FontBigNumbers glyph height. */
#define GAP            4
#define BODY_PITCH     12 /* FontSecondary line + 4 px gap. */
#define BEAT_SIZE      10
#define BEAT_PITCH     15 /* Four 10 px beats with 5 px gaps fill 55 px of the column. */
#define HINT_Y         101
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

typedef enum {
    IconNone,
    IconPlay,
    IconPause,
    IconStop,
    IconCheck,
    IconBack,
} FooterIcon;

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
    case IconPlay:
        for(int32_t i = 0; i < 5; i++) {
            canvas_draw_line(canvas, x + 3 + i, y + 1 + i, x + 3 + i, y + 10 - i);
        }
        break;
    case IconPause:
        canvas_draw_box(canvas, x + 3, y + 2, 2, 8);
        canvas_draw_box(canvas, x + 7, y + 2, 2, 8);
        break;
    case IconStop:
        canvas_draw_box(canvas, x + 2, y + 2, 8, 8);
        break;
    case IconCheck:
        /* Two-pixel tick: OK confirms and silences the alarm. */
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, x + 1, y + 5 + d, x + 4, y + 8 + d);
            canvas_draw_line(canvas, x + 4, y + 8 + d, x + 10, y + 2 + d);
        }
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

static void draw_footer(Canvas* canvas, KineticTimerMode mode, FooterIcon center) {
    char position[8];
    snprintf(
        position,
        sizeof(position),
        "%u/%u",
        (unsigned)((mode % KineticTimerModeCount) + 1),
        (unsigned)KineticTimerModeCount);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, position);
    draw_icon(canvas, ICON_CENTER_X, FOOTER_Y, center);
    draw_icon(canvas, ICON_RIGHT_X, FOOTER_Y, IconBack);
}

/* One line of body text above the footer, for gestures without an icon.
 * `fallback` replaces `hint` when `hint` is wider than the 56 px column. */
static void draw_hint(Canvas* canvas, const char* hint, const char* fallback) {
    canvas_set_font(canvas, FontSecondary);
    if(fallback && canvas_string_width(canvas, hint) > CONTENT_W) hint = fallback;
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, hint);
}

/* Draws "a:b" in FontBigNumbers on one line when it fits the 56 px column,
 * otherwise stacks `a` above `b` (UI Kit rule for wide times).
 * Returns the top y of the next free row. */
static int32_t draw_big_pair(Canvas* canvas, const char* a, const char* b) {
    char joined[16];
    snprintf(joined, sizeof(joined), "%s:%s", a, b);

    canvas_set_font(canvas, FontBigNumbers);
    if(canvas_string_width(canvas, joined) <= CONTENT_W) {
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, joined);
        return BIG_Y + BIG_H + GAP;
    }
    const int32_t second_y = BIG_Y + BIG_H + GAP;
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, a);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, second_y, AlignCenter, AlignTop, b);
    return second_y + BIG_H + GAP;
}

/* ---- countdown ---- */

static void draw_countdown(Canvas* canvas, const KineticTimerState* state) {
    const KineticCountdown* countdown = &state->countdown;
    const KineticCountdownPhase phase = countdown->phase;

    draw_header(canvas, "Countdown");
    switch(phase) {
    case KineticCountdownRunning:
        draw_chip(canvas, "Running", true);
        break;
    case KineticCountdownPaused:
        draw_chip(canvas, "Paused", false);
        break;
    case KineticCountdownDone:
        draw_chip(canvas, "Done", true);
        break;
    case KineticCountdownReady:
    default:
        draw_chip(canvas, "Ready", false);
        break;
    }

    /* Round up so the readout reaches 00:00 only when time is up. */
    const uint32_t shown =
        phase == KineticCountdownDone ? 0u : (countdown->remaining_ms + 999u) / 1000u;
    char minutes[4];
    char seconds[4];
    snprintf(minutes, sizeof(minutes), "%02u", (unsigned)((shown / 60u) % 100u));
    snprintf(seconds, sizeof(seconds), "%02u", (unsigned)(shown % 60u));
    int32_t y = draw_big_pair(canvas, minutes, seconds);

    if(phase == KineticCountdownRunning || phase == KineticCountdownPaused) {
        char total[16];
        snprintf(
            total,
            sizeof(total),
            "of %u:%02u",
            (unsigned)((countdown->duration_s / 60u) % 100u),
            (unsigned)(countdown->duration_s % 60u));
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, total);
    }

    FooterIcon center = IconPlay;
    switch(phase) {
    case KineticCountdownRunning:
        draw_hint(canvas, "Hold OK Reset", "Hold Reset");
        center = IconPause;
        break;
    case KineticCountdownPaused:
        draw_hint(canvas, "Hold OK Reset", "Hold Reset");
        break;
    case KineticCountdownDone:
        draw_hint(canvas, "OK Dismiss", "Dismiss");
        center = IconCheck;
        break;
    case KineticCountdownReady:
    default:
        draw_hint(canvas, "Hold Up Preset", "Hold Preset");
        break;
    }
    draw_footer(canvas, state->mode, center);
}

/* ---- metronome ---- */

/* Four beat squares. The last beat played is filled; beat 1 carries an accent bar. */
static void draw_beats(Canvas* canvas, int32_t y, const KineticMetronome* metronome) {
    const int32_t width = (int32_t)KINETIC_METRONOME_BEATS * BEAT_PITCH - (BEAT_PITCH - BEAT_SIZE);
    int32_t x = (SCREEN_W - width) / 2;
    for(uint8_t i = 0; i < KINETIC_METRONOME_BEATS; i++) {
        if(metronome->running && i == metronome->beat) {
            canvas_draw_box(canvas, x, y, BEAT_SIZE, BEAT_SIZE);
        } else {
            canvas_draw_frame(canvas, x, y, BEAT_SIZE, BEAT_SIZE);
        }
        if(i == 0) {
            canvas_draw_box(canvas, x, y + BEAT_SIZE + 2, BEAT_SIZE, 2);
        }
        x += BEAT_PITCH;
    }
}

static void draw_metronome(Canvas* canvas, const KineticTimerState* state) {
    const KineticMetronome* metronome = &state->metronome;

    draw_header(canvas, "Metronome");
    if(metronome->running) {
        draw_chip(canvas, "Beat", metronome->pulse);
    } else {
        draw_chip(canvas, "Idle", false);
    }

    char bpm[8];
    snprintf(bpm, sizeof(bpm), "%u", (unsigned)(metronome->bpm % 1000u));
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, BIG_Y, AlignCenter, AlignTop, bpm);

    int32_t y = BIG_Y + BIG_H + GAP;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, "BPM");
    y += BODY_PITCH + GAP;
    draw_beats(canvas, y, metronome);

    draw_hint(canvas, "Up Down Tempo", "Tempo");
    draw_footer(canvas, state->mode, metronome->running ? IconStop : IconPlay);
}

/* ---- entry ---- */

void kinetic_timer_draw(Canvas* canvas, const KineticTimerState* state) {
    canvas_clear(canvas);
    if(state->mode == KineticTimerModeMetronome) {
        draw_metronome(canvas, state);
    } else {
        draw_countdown(canvas, state);
    }
}
