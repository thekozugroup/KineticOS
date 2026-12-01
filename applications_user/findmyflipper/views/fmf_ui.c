#include "fmf_ui.h"

void fmf_ui_title(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 4, AlignLeft, AlignTop, title);
    canvas_draw_line(canvas, 4, 15, FMF_UI_WIDTH - 1, 15);
}

void fmf_ui_chip(Canvas* canvas, int32_t y, const char* text, bool filled) {
    canvas_set_font(canvas, FontSecondary);

    size_t width = canvas_string_width(canvas, text) + 2 * FMF_UI_CHIP_PADDING;
    if(width > FMF_UI_WIDTH) width = FMF_UI_WIDTH;
    int32_t x = (FMF_UI_WIDTH - (int32_t)width) / 2;

    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_rbox(canvas, x, y, width, FMF_UI_CHIP_HEIGHT, 3);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, width, FMF_UI_CHIP_HEIGHT, 3);
    }
    canvas_draw_str_aligned(canvas, FMF_UI_WIDTH / 2, y + 3, AlignCenter, AlignTop, text);
    canvas_set_color(canvas, ColorBlack);
}

void fmf_ui_footer(Canvas* canvas, const Icon* ok_icon, const Icon* back_icon) {
    canvas_set_color(canvas, ColorBlack);
    if(ok_icon) canvas_draw_icon(canvas, FMF_UI_FOOTER_OK_X, FMF_UI_FOOTER_Y, ok_icon);
    if(back_icon) canvas_draw_icon(canvas, FMF_UI_FOOTER_BACK_X, FMF_UI_FOOTER_Y, back_icon);
}

void fmf_ui_rssi_bars(Canvas* canvas, int32_t x, int32_t y, int8_t rssi_dbm) {
    static const int8_t thresholds[] = {-90, -80, -70, -60};

    for(size_t i = 0; i < 4; i++) {
        int32_t height = 3 + (int32_t)i * 2;
        int32_t bar_x = x + (int32_t)i * 4;
        int32_t bar_y = y + 9 - height;
        if(rssi_dbm >= thresholds[i]) {
            canvas_draw_box(canvas, bar_x, bar_y, 3, height);
        } else {
            /* Empty bar: baseline only, so strength still reads at a glance. */
            canvas_draw_box(canvas, bar_x, y + 8, 3, 1);
        }
    }
}
