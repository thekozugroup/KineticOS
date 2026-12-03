#include "kinetic_portrait.h"

#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <string.h>

bool kinetic_portrait_is_vertical(const Canvas* canvas) {
    return canvas_width(canvas) < canvas_height(canvas);
}

int32_t kinetic_portrait_header(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    if(title && *title) {
        canvas_set_font(canvas, FontPrimary);
        FuriString* scratch = furi_string_alloc_set(title);
        // Header text is single line: cut at the first line break
        size_t newline = furi_string_search_char(scratch, '\n', 0);
        if(newline != FURI_STRING_FAILURE) furi_string_left(scratch, newline);
        elements_string_fit_width(canvas, scratch, KINETIC_PORTRAIT_COLUMN);
        canvas_draw_str_aligned(
            canvas,
            KINETIC_PORTRAIT_MARGIN,
            12,
            AlignLeft,
            AlignBottom,
            furi_string_get_cstr(scratch));
        furi_string_free(scratch);
    }
    canvas_draw_line(
        canvas, KINETIC_PORTRAIT_MARGIN, 15, KINETIC_PORTRAIT_WIDTH - KINETIC_PORTRAIT_MARGIN - 1, 15);
    return KINETIC_PORTRAIT_CONTENT_Y;
}

static int32_t kinetic_portrait_text_impl(
    Canvas* canvas,
    Font font,
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t bottom,
    Align horizontal,
    const char* text,
    bool draw) {
    if(!text || !*text || width <= 0) return y;

    canvas_set_font(canvas, font);
    const CanvasFontParameters* params = canvas_get_font_params(canvas, font);
    const int32_t pitch = params->leading_default;
    FuriString* line = furi_string_alloc();

    const char* cursor = text;
    while(*cursor && (y + params->height) <= bottom) {
        size_t length = 0;
        size_t last_space = 0;
        bool overflow = false;
        furi_string_reset(line);

        while(cursor[length] && cursor[length] != '\n') {
            furi_string_push_back(line, cursor[length]);
            if((int32_t)canvas_string_width(canvas, furi_string_get_cstr(line)) > width) {
                furi_string_left(line, length);
                overflow = true;
                break;
            }
            if(cursor[length] == ' ') last_space = length;
            length++;
        }

        size_t consumed = 0;
        if(overflow) {
            if(last_space > 0) {
                furi_string_left(line, last_space);
                consumed = last_space + 1;
            } else if(length == 0) {
                // A single glyph wider than the column: draw it anyway
                furi_string_set_strn(line, cursor, 1);
                consumed = 1;
            } else {
                consumed = length;
            }
        } else {
            consumed = length + (cursor[length] == '\n' ? 1 : 0);
        }

        int32_t draw_x = x;
        if(horizontal == AlignCenter) {
            draw_x = x + width / 2;
        } else if(horizontal == AlignRight) {
            draw_x = x + width;
        }
        if(draw) {
            canvas_draw_str_aligned(
                canvas, draw_x, y, horizontal, AlignTop, furi_string_get_cstr(line));
        }

        y += pitch;
        cursor += consumed;
    }

    furi_string_free(line);
    return y;
}

int32_t kinetic_portrait_text(
    Canvas* canvas,
    Font font,
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t bottom,
    Align horizontal,
    const char* text) {
    return kinetic_portrait_text_impl(canvas, font, x, y, width, bottom, horizontal, text, true);
}

int32_t kinetic_portrait_text_height(Canvas* canvas, Font font, int32_t width, const char* text) {
    return kinetic_portrait_text_impl(
        canvas, font, 0, 0, width, INT16_MAX, AlignLeft, text, false);
}

void kinetic_portrait_button(
    Canvas* canvas,
    int32_t y,
    KineticPortraitButton button,
    const char* label) {
    const int32_t x = 2;
    const int32_t width = KINETIC_PORTRAIT_WIDTH - 4;
    const int32_t height = KINETIC_PORTRAIT_BUTTON_H;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, x, y, width, height, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    FuriString* scratch = furi_string_alloc_set(label ? label : "");
    elements_string_fit_width(canvas, scratch, width - 18);
    const int32_t text_y = y + height / 2 + 1;

    if(button == KineticPortraitButtonLeft) {
        canvas_draw_icon(canvas, x + 4, y + 3, &I_ButtonLeft_4x7);
        canvas_draw_str_aligned(
            canvas, x + 12, text_y, AlignLeft, AlignCenter, furi_string_get_cstr(scratch));
    } else if(button == KineticPortraitButtonRight) {
        canvas_draw_icon(canvas, x + width - 8, y + 3, &I_ButtonRight_4x7);
        canvas_draw_str_aligned(
            canvas, x + width - 12, text_y, AlignRight, AlignCenter, furi_string_get_cstr(scratch));
    } else {
        const int32_t text_width = canvas_string_width(canvas, furi_string_get_cstr(scratch));
        int32_t start = KINETIC_PORTRAIT_CENTER - (text_width + 10) / 2;
        if(start < x + 2) start = x + 2;
        canvas_draw_icon(canvas, start, y + 3, &I_ButtonCenter_7x7);
        canvas_draw_str_aligned(
            canvas, start + 10, text_y, AlignLeft, AlignCenter, furi_string_get_cstr(scratch));
    }

    furi_string_free(scratch);
    canvas_set_color(canvas, ColorBlack);
}

int32_t kinetic_portrait_buttons_height(size_t count) {
    if(count == 0) return 0;
    return (int32_t)count * (KINETIC_PORTRAIT_BUTTON_H + KINETIC_PORTRAIT_BUTTON_GAP);
}

int32_t kinetic_portrait_buttons(
    Canvas* canvas,
    const char* left,
    const char* center,
    const char* right) {
    const char* labels[3] = {left, center, right};
    const KineticPortraitButton kinds[3] = {
        KineticPortraitButtonLeft, KineticPortraitButtonCenter, KineticPortraitButtonRight};

    size_t count = 0;
    for(size_t i = 0; i < 3; i++) {
        if(labels[i] && *labels[i]) count++;
    }

    const int32_t bottom = canvas_height(canvas);
    int32_t y = bottom - kinetic_portrait_buttons_height(count) + KINETIC_PORTRAIT_BUTTON_GAP;
    const int32_t top = count ? y - KINETIC_PORTRAIT_BUTTON_GAP : bottom;
    for(size_t i = 0; i < 3; i++) {
        if(!(labels[i] && *labels[i])) continue;
        kinetic_portrait_button(canvas, y, kinds[i], labels[i]);
        y += KINETIC_PORTRAIT_BUTTON_H + KINETIC_PORTRAIT_BUTTON_GAP;
    }
    return top;
}

bool kinetic_portrait_text_fits(Canvas* canvas, int32_t x, Align horizontal, const char* text) {
    if(!text || !*text) return true;
    if(x < 0 || x >= KINETIC_PORTRAIT_WIDTH) return false;

    FuriString* line = furi_string_alloc();
    bool fits = true;
    const char* cursor = text;
    while(fits) {
        const char* end = strchr(cursor, '\n');
        const size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
        furi_string_set_strn(line, cursor, length);
        const int32_t width = canvas_string_width(canvas, furi_string_get_cstr(line));

        int32_t left = x;
        if(horizontal == AlignCenter) {
            left = x - width / 2;
        } else if(horizontal == AlignRight) {
            left = x - width;
        }
        if(left < 0 || left + width > KINETIC_PORTRAIT_WIDTH) fits = false;

        if(!end) break;
        cursor = end + 1;
    }
    furi_string_free(line);
    return fits;
}
