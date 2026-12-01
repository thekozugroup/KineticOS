#pragma once

#include <gui/canvas.h>

enum {
    InfraredRemoteCellWidth = 24,
    InfraredRemoteCellHeight = 22,
    InfraredRemoteCellRadius = 4,
};

static inline void infrared_remote_draw_button(
    Canvas* canvas,
    uint8_t center_x,
    uint8_t y,
    const Icon* icon,
    bool selected) {
    const int32_t x = center_x - InfraredRemoteCellWidth / 2;
    if(selected) {
        canvas_draw_rbox(
            canvas, x, y, InfraredRemoteCellWidth, InfraredRemoteCellHeight, InfraredRemoteCellRadius);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(
            canvas, x, y, InfraredRemoteCellWidth, InfraredRemoteCellHeight, InfraredRemoteCellRadius);
    }
    canvas_draw_icon(
        canvas,
        x + (InfraredRemoteCellWidth - icon_get_width(icon)) / 2,
        y + (InfraredRemoteCellHeight - icon_get_height(icon)) / 2,
        icon);
    canvas_set_color(canvas, ColorBlack);
}
