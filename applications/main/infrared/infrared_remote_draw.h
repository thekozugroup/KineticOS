#pragma once

#include <gui/canvas.h>

enum {
    InfraredRemoteCellWidth = 24,
    InfraredRemoteCellHeight = 22,
    InfraredRemoteCellRadius = 4,
};

// Kinetic portrait grid shared by saved remotes and universal presets.
enum {
    InfraredRemoteMargin = 4,
    InfraredRemoteColumn = 56,
    InfraredRemoteGridTop = 19,
    InfraredRemoteGridRows = 3,
    InfraredRemoteRowPitch = 30,
    InfraredRemoteLabelBaseline = 112,
    InfraredRemoteFooterY = 116,
    InfraredRemoteFooterCenterX = 26,
    InfraredRemoteFooterRightX = 49,
};

static inline void infrared_remote_draw_rule(Canvas* canvas) {
    canvas_draw_line(
        canvas, InfraredRemoteMargin, 15, InfraredRemoteMargin + InfraredRemoteColumn - 1, 15);
}

static inline void infrared_remote_draw_title(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, InfraredRemoteMargin, 12, AlignLeft, AlignBottom, title);
    infrared_remote_draw_rule(canvas);
}

static inline void infrared_remote_draw_button(
    Canvas* canvas,
    uint8_t center_x,
    uint8_t y,
    const Icon* icon,
    bool selected) {
    const int32_t x = center_x - InfraredRemoteCellWidth / 2;
    if(selected) {
        canvas_draw_rbox(
            canvas,
            x,
            y,
            InfraredRemoteCellWidth,
            InfraredRemoteCellHeight,
            InfraredRemoteCellRadius);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(
            canvas,
            x,
            y,
            InfraredRemoteCellWidth,
            InfraredRemoteCellHeight,
            InfraredRemoteCellRadius);
    }
    canvas_draw_icon(
        canvas,
        x + (InfraredRemoteCellWidth - icon_get_width(icon)) / 2,
        y + (InfraredRemoteCellHeight - icon_get_height(icon)) / 2,
        icon);
    canvas_set_color(canvas, ColorBlack);
}
