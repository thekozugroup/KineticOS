// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Macros: opt-in USB HID shortcut pad. Clean-room implementation.
#include "kinetic_macros.h"

#include <gui/canvas.h>
#include <stdio.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  status chip at y = 20 (15 px), four 60 x 14 rows from y = 39,
 *                     pitch 15; host mode hint at y = 101
 *   Footer   112..127 12 px slots at y = 116: left x = 4 (pos/total or Sent),
 *                     center x = 26 (Send), right x = 49 (Back)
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
#define ROW_Y          39 /* Chip bottom + 4 px gap. */
#define ROW_X          2
#define ROW_W          60
#define ROW_H          14
#define ROW_PITCH      15
#define ROW_RADIUS     4
#define ROW_LABEL_X    6
#define HINT_Y         101
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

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

/* Send: a paper plane pointing right. */
static void draw_send_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x + 1, y + 1, x + 10, y + 6);
    canvas_draw_line(canvas, x + 10, y + 6, x + 1, y + 10);
    canvas_draw_line(canvas, x + 1, y + 1, x + 3, y + 6);
    canvas_draw_line(canvas, x + 3, y + 6, x + 1, y + 10);
    canvas_draw_line(canvas, x + 3, y + 6, x + 7, y + 6);
}

/* Back: corner arrow, head at the left, hook down the right side. */
static void draw_back_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

static void draw_footer(Canvas* canvas, const KineticMacrosState* state) {
    char left[8];
    if(kinetic_macros_sent_visible(state)) {
        snprintf(left, sizeof(left), "Sent");
    } else {
        snprintf(
            left,
            sizeof(left),
            "%u/%u",
            (unsigned)((state->focus % KINETIC_MACROS_COUNT) + 1),
            (unsigned)KINETIC_MACROS_COUNT);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, left);
    /* OK sends only while a host is connected, so the slot is empty otherwise. */
    if(state->connected) draw_send_icon(canvas, ICON_CENTER_X, FOOTER_Y);
    draw_back_icon(canvas, ICON_RIGHT_X, FOOTER_Y);
}

/* ---- list ---- */

static void draw_row(
    Canvas* canvas,
    int32_t y,
    const KineticMacro* macro,
    bool focused,
    bool host_pc) {
    canvas_set_color(canvas, ColorBlack);
    if(focused) {
        canvas_draw_rbox(canvas, ROW_X, y, ROW_W, ROW_H, ROW_RADIUS);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_set_font(canvas, FontSecondary);
    const int32_t mid = y + ROW_H / 2;
    canvas_draw_str_aligned(canvas, ROW_LABEL_X, mid, AlignLeft, AlignCenter, macro->label);
    if(macro->kind == KineticMacroKindHost) {
        /* The modifier the chord will use, so the mode is visible on the row. */
        canvas_draw_str_aligned(
            canvas, SCREEN_W - ROW_LABEL_X, mid, AlignRight, AlignCenter, host_pc ? "Ctrl" : "Cmd");
    }
    canvas_set_color(canvas, ColorBlack);
}

void kinetic_macros_draw(Canvas* canvas, const KineticMacrosState* state) {
    canvas_clear(canvas);
    draw_header(canvas, "Macros");
    draw_chip(canvas, state->connected ? "USB" : "No USB", state->connected);

    for(uint32_t i = 0; i < KINETIC_MACROS_VISIBLE; i++) {
        uint32_t index = state->scroll + i;
        if(index >= KINETIC_MACROS_COUNT) break;
        draw_row(
            canvas,
            ROW_Y + (int32_t)i * ROW_PITCH,
            &kinetic_macros[index],
            index == state->focus,
            state->host_pc);
    }

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, state->host_pc ? "< PC >" : "< Mac >");

    draw_footer(canvas, state);
}
