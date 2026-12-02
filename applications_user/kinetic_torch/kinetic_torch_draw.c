// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Torch: portrait light, tone and LED marker. Clean-room implementation.
#include "kinetic_torch.h"

#include <gui/canvas.h>
#include <stdio.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  status chip at y = 20 (15 px), value block from y = 39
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
#define VALUE_Y        39 /* Chip bottom + 4 px gap. */
#define BIG_H          15 /* FontBigNumbers glyph height. */
#define GAP            4
#define BODY_PITCH     12 /* FontSecondary line + 4 px gap. */
#define PANEL_Y        60 /* Strobe panel: lit = white, dark = black. */
#define PANEL_H        36
#define DOTS_Y         64
#define DOT_SIZE       6
#define HINT_Y         101
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

typedef enum {
    IconNone,
    IconPower,
    IconPlay,
    IconStop,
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
    case IconPower:
        /* Ring open at the top with a stem through the gap: OK turns it on or off. */
        canvas_draw_circle(canvas, x + 6, y + 6, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x + 5, y + 1, 3, 3);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_line(canvas, x + 6, y + 0, x + 6, y + 5);
        break;
    case IconPlay:
        for(int32_t i = 0; i < 5; i++) {
            canvas_draw_line(canvas, x + 3 + i, y + 1 + i, x + 3 + i, y + 10 - i);
        }
        break;
    case IconStop:
        canvas_draw_box(canvas, x + 2, y + 2, 8, 8);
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

static void draw_footer(Canvas* canvas, KineticTorchMode mode, FooterIcon center) {
    char position[8];
    snprintf(
        position,
        sizeof(position),
        "%u/%u",
        (unsigned)((mode % KineticTorchModeCount) + 1),
        (unsigned)KineticTorchModeCount);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, position);
    draw_icon(canvas, ICON_CENTER_X, FOOTER_Y, center);
    draw_icon(canvas, ICON_RIGHT_X, FOOTER_Y, IconBack);
}

/* One centered line of body text. `fallback` replaces `text` when `text`
 * is wider than the 56 px column. */
static void draw_line_fit(Canvas* canvas, int32_t y, const char* text, const char* fallback) {
    canvas_set_font(canvas, FontSecondary);
    if(fallback && canvas_string_width(canvas, text) > CONTENT_W) text = fallback;
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, text);
}

/* One line of body text above the footer, for gestures without an icon. */
static void draw_hint(Canvas* canvas, const char* hint, const char* fallback) {
    draw_line_fit(canvas, HINT_Y, hint, fallback);
}

/* A row of position dots: the current item filled, the rest outlined. */
static void draw_dots(Canvas* canvas, int32_t y, uint8_t count, uint8_t current) {
    const int32_t pitch = DOT_SIZE + GAP;
    const int32_t width = (int32_t)count * pitch - GAP;
    int32_t x = (SCREEN_W - width) / 2;
    for(uint8_t i = 0; i < count; i++) {
        if(i == current) {
            canvas_draw_box(canvas, x, y, DOT_SIZE, DOT_SIZE);
        } else {
            canvas_draw_frame(canvas, x, y, DOT_SIZE, DOT_SIZE);
        }
        x += pitch;
    }
}

/* ---- light ---- */

static void draw_light(Canvas* canvas, const KineticTorchState* state) {
    const KineticTorchPattern pattern = state->pattern % KineticTorchPatternCount;

    draw_header(canvas, "Light");
    draw_chip(canvas, state->light_on ? "Active" : "Off", state->light_on);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, VALUE_Y, AlignCenter, AlignTop, kinetic_torch_pattern_names[pattern]);

    if(state->light_on) {
        /* Lit: leave the panel white so the backlight shines through.
         * Dark phase of a strobe or SOS: fill it so the LCD blinks too. */
        if(!state->light_lit) {
            canvas_draw_box(canvas, MARGIN, PANEL_Y, CONTENT_W, PANEL_H);
        }
    } else {
        draw_dots(canvas, DOTS_Y, KineticTorchPatternCount, (uint8_t)pattern);
        draw_line_fit(canvas, DOTS_Y + DOT_SIZE + 8, "Pin A7 + LED", "A7 + LED");
        draw_hint(canvas, "Up Down Pattern", "Up Pattern");
    }

    draw_footer(canvas, state->mode, IconPower);
}

/* ---- tone ---- */

static void draw_tone(Canvas* canvas, const KineticTorchState* state) {
    const uint8_t index = state->tone_index % KINETIC_TORCH_TONE_COUNT;

    draw_header(canvas, "Tone");
    draw_chip(
        canvas, state->tone_on ? "Playing" : (state->tone_busy ? "Busy" : "Off"), state->tone_on);

    char hz[12];
    snprintf(hz, sizeof(hz), "%lu", (unsigned long)(kinetic_torch_tone_hz[index] % 100000UL));
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, VALUE_Y, AlignCenter, AlignTop, hz);

    int32_t y = VALUE_Y + BIG_H + GAP;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, "Hz");
    y += BODY_PITCH;
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, kinetic_torch_tone_names[index]);
    y += BODY_PITCH;
    draw_dots(canvas, y, KINETIC_TORCH_TONE_COUNT, index);

    draw_hint(canvas, "Up Down Pitch", "Up Pitch");
    draw_footer(canvas, state->mode, state->tone_on ? IconStop : IconPlay);
}

/* ---- LED ---- */

static void draw_led(Canvas* canvas, const KineticTorchState* state) {
    const uint8_t index = state->led_index % KINETIC_TORCH_LED_COUNT;

    draw_header(canvas, "LED");
    draw_chip(canvas, state->led_on ? "On" : "Off", state->led_on);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, VALUE_Y, AlignCenter, AlignTop, kinetic_torch_led_names[index]);
    draw_dots(canvas, DOTS_Y, KINETIC_TORCH_LED_COUNT, index);

    draw_hint(canvas, "Up Down Color", "Up Color");
    draw_footer(canvas, state->mode, IconPower);
}

/* ---- entry ---- */

void kinetic_torch_draw(Canvas* canvas, const KineticTorchState* state) {
    canvas_clear(canvas);
    switch(state->mode) {
    case KineticTorchModeTone:
        draw_tone(canvas, state);
        break;
    case KineticTorchModeLed:
        draw_led(canvas, state);
        break;
    case KineticTorchModeLight:
    case KineticTorchModeCount:
    default:
        draw_light(canvas, state);
        break;
    }
}
