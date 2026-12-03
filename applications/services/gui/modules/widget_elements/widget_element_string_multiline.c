#include "widget_element_i.h"
#include <gui/elements.h>
#include "../kinetic_portrait.h"

typedef struct {
    uint8_t x;
    uint8_t y;
    Align horizontal;
    Align vertical;
    Font font;
    FuriString* text;
} GuiStringMultiLineModel;

static void gui_string_multiline_draw(Canvas* canvas, WidgetElement* element) {
    furi_assert(canvas);
    furi_assert(element);
    GuiStringMultiLineModel* model = element->model;

    if(furi_string_size(model->text)) {
        canvas_set_font(canvas, model->font);
        elements_multiline_text_aligned(
            canvas,
            model->x,
            model->y,
            model->horizontal,
            model->vertical,
            furi_string_get_cstr(model->text));
    }
}

static int32_t gui_string_multiline_draw_portrait(
    Canvas* canvas,
    WidgetElement* element,
    int32_t y,
    int32_t bottom) {
    GuiStringMultiLineModel* model = element->model;
    if(!furi_string_size(model->text)) return y;
    const Align horizontal = model->horizontal == AlignCenter ? AlignCenter : AlignLeft;
    return kinetic_portrait_text(
               canvas,
               model->font,
               KINETIC_PORTRAIT_MARGIN,
               y,
               KINETIC_PORTRAIT_COLUMN,
               bottom,
               horizontal,
               furi_string_get_cstr(model->text)) +
           1;
}

static void gui_string_multiline_free(WidgetElement* gui_string) {
    furi_assert(gui_string);

    GuiStringMultiLineModel* model = gui_string->model;
    furi_string_free(model->text);
    free(gui_string->model);
    free(gui_string);
}

WidgetElement* widget_element_string_multiline_create(
    uint8_t x,
    uint8_t y,
    Align horizontal,
    Align vertical,
    Font font,
    const char* text) {
    furi_assert(text);

    // Allocate and init model
    GuiStringMultiLineModel* model = malloc(sizeof(GuiStringMultiLineModel));
    model->x = x;
    model->y = y;
    model->horizontal = horizontal;
    model->vertical = vertical;
    model->font = font;
    model->text = furi_string_alloc_set(text);

    // Allocate and init Element
    WidgetElement* gui_string = malloc(sizeof(WidgetElement));
    gui_string->parent = NULL;
    gui_string->input = NULL;
    gui_string->draw = gui_string_multiline_draw;
    gui_string->draw_portrait = gui_string_multiline_draw_portrait;
    gui_string->free = gui_string_multiline_free;
    gui_string->model = model;

    return gui_string;
} //-V773
