#include "widget_element_i.h"
#include <gui/elements.h>
#include "../kinetic_portrait.h"

typedef struct {
    uint8_t x;
    uint8_t y;
    uint8_t width;
    uint8_t height;
    Align horizontal;
    Align vertical;
    FuriString* text;
    bool strip_to_dots;
} GuiTextBoxModel;

static void gui_text_box_draw(Canvas* canvas, WidgetElement* element) {
    furi_assert(canvas);
    furi_assert(element);
    GuiTextBoxModel* model = element->model;

    if(furi_string_size(model->text)) {
        elements_text_box(
            canvas,
            model->x,
            model->y,
            model->width,
            model->height,
            model->horizontal,
            model->vertical,
            furi_string_get_cstr(model->text),
            model->strip_to_dots);
    }
}

static int32_t
    gui_text_box_draw_portrait(Canvas* canvas, WidgetElement* element, int32_t y, int32_t bottom) {
    GuiTextBoxModel* model = element->model;
    if(!furi_string_size(model->text) || y >= bottom) return y;

    // Measured on the raw text, so markup makes this a safe over-estimate
    int32_t height = kinetic_portrait_text_height(
        canvas, FontSecondary, KINETIC_PORTRAIT_COLUMN, furi_string_get_cstr(model->text));
    if(height > bottom - y) height = bottom - y;
    if(height <= 0) return y;

    elements_text_box(
        canvas,
        KINETIC_PORTRAIT_MARGIN,
        y,
        KINETIC_PORTRAIT_COLUMN,
        height,
        model->horizontal == AlignCenter ? AlignCenter : AlignLeft,
        AlignTop,
        furi_string_get_cstr(model->text),
        model->strip_to_dots);
    return y + height + 1;
}

static void gui_text_box_free(WidgetElement* gui_string) {
    furi_assert(gui_string);

    GuiTextBoxModel* model = gui_string->model;
    furi_string_free(model->text);
    free(gui_string->model);
    free(gui_string);
}

WidgetElement* widget_element_text_box_create(
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    Align horizontal,
    Align vertical,
    const char* text,
    bool strip_to_dots) {
    furi_assert(text);

    // Allocate and init model
    GuiTextBoxModel* model = malloc(sizeof(GuiTextBoxModel));
    model->x = x;
    model->y = y;
    model->width = width;
    model->height = height;
    model->horizontal = horizontal;
    model->vertical = vertical;
    model->text = furi_string_alloc_set(text);
    model->strip_to_dots = strip_to_dots;

    // Allocate and init Element
    WidgetElement* gui_string = malloc(sizeof(WidgetElement));
    gui_string->parent = NULL;
    gui_string->input = NULL;
    gui_string->draw = gui_text_box_draw;
    gui_string->draw_portrait = gui_text_box_draw_portrait;
    gui_string->free = gui_text_box_free;
    gui_string->model = model;

    return gui_string;
} //-V773
