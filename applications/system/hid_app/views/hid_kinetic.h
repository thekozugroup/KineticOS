/**
 * @file hid_kinetic.h
 * KineticOS portrait helpers shared by the Remote (HID) views.
 *
 * Every Remote view renders in the 64 x 128 portrait canvas
 * (ViewOrientationVertical): title at x = 4 with a rule at y = 15,
 * radius 4 pills, footer icons at y = 116.
 */
#pragma once

#include <gui/canvas.h>
#include "hid_icons.h"

#define HID_KINETIC_WIDTH    (64)
#define HID_KINETIC_MARGIN   (4)
#define HID_KINETIC_RULE_END (59)
#define HID_KINETIC_FOOTER_Y (116)

/** Title and rule. On Bluetooth the link icon sits at the right of the title,
 *  so titles stay short (about 40 px). */
static inline void hid_kinetic_header(Canvas* canvas, const char* title, bool connected) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, HID_KINETIC_MARGIN, 12, AlignLeft, AlignBottom, title);
    canvas_draw_line(canvas, HID_KINETIC_MARGIN, 15, HID_KINETIC_RULE_END, 15);
#ifdef HID_TRANSPORT_BLE
    canvas_draw_icon(
        canvas, 45, 0, connected ? &I_Ble_connected_15x15 : &I_Ble_disconnected_15x15);
#else
    UNUSED(connected);
#endif
    canvas_set_font(canvas, FontSecondary);
}

/** Footer: hint text next to the back icon at y = 116 */
static inline void hid_kinetic_footer(Canvas* canvas, const char* hint) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(hint && *hint) {
        canvas_draw_str_aligned(
            canvas, 46, HID_KINETIC_FOOTER_Y + 6, AlignRight, AlignCenter, hint);
    }
    canvas_draw_icon(canvas, 49, HID_KINETIC_FOOTER_Y, &I_KineticActionBack_12x12);
}

/** One full-width legend row: key on the left, action on the right */
static inline void hid_kinetic_legend(Canvas* canvas, int32_t y, const char* key, const char* action) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, HID_KINETIC_MARGIN, y, AlignLeft, AlignTop, key);
    canvas_draw_str_aligned(canvas, HID_KINETIC_RULE_END, y, AlignRight, AlignTop, action);
}

/** Radius 4 pill, filled when active, with centered label */
static inline void
    hid_kinetic_pill(Canvas* canvas, int32_t y, int32_t height, bool active, const char* label) {
    const int32_t x = 2;
    const int32_t width = HID_KINETIC_WIDTH - 4;
    canvas_set_color(canvas, ColorBlack);
    if(active) {
        canvas_draw_rbox(canvas, x, y, width, height, 4);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, width, height, 4);
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, HID_KINETIC_WIDTH / 2, y + height / 2 + 1, AlignCenter, AlignCenter, label);
    canvas_set_color(canvas, ColorBlack);
}
