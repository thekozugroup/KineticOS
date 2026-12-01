#pragma once

#include <gui/elements.h>

enum {
    InfraredRemoteCellWidth = 24,
    InfraredRemoteCellHeight = 22,
};

static inline void infrared_remote_draw_button(
    Canvas* canvas,
    uint8_t center_x,
    uint8_t y,
    const Icon* icon,
    bool selected) {
    const int32_t x = center_x - InfraredRemoteCellWidth / 2;
    if(selected) {
        elements_slightly_rounded_box(
            canvas, x, y, InfraredRemoteCellWidth, InfraredRemoteCellHeight);
        canvas_set_color(canvas, ColorWhite);
    } else {
        elements_slightly_rounded_frame(
            canvas, x, y, InfraredRemoteCellWidth, InfraredRemoteCellHeight);
    }
    canvas_draw_icon(
        canvas,
        x + (InfraredRemoteCellWidth - icon_get_width(icon)) / 2,
        y + (InfraredRemoteCellHeight - icon_get_height(icon)) / 2,
        icon);
    canvas_set_color(canvas, ColorBlack);
}
