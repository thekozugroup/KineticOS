#include "widget_element_i.h"
#include <gui/elements.h>
#include "../kinetic_portrait.h"

typedef struct {
    GuiButtonType button_type;
    FuriString* text;
    ButtonCallback callback;
    void* context;
} GuiButtonModel;

static void gui_button_draw_portrait_row(Canvas* canvas, WidgetElement* element, int32_t y) {
    GuiButtonModel* model = element->model;
    KineticPortraitButton kind = KineticPortraitButtonCenter;
    if(model->button_type == GuiButtonTypeLeft) {
        kind = KineticPortraitButtonLeft;
    } else if(model->button_type == GuiButtonTypeRight) {
        kind = KineticPortraitButtonRight;
    }
    if(y < 0) {
        // Fixed slot per type: right at the bottom, center above it, left on top
        const int32_t pitch = KINETIC_PORTRAIT_BUTTON_H + KINETIC_PORTRAIT_BUTTON_GAP;
        const int32_t slot = model->button_type == GuiButtonTypeRight  ? 1 :
                             model->button_type == GuiButtonTypeCenter ? 2 :
                                                                         3;
        y = (int32_t)canvas_height(canvas) - slot * pitch + KINETIC_PORTRAIT_BUTTON_GAP;
    }
    kinetic_portrait_button(canvas, y, kind, furi_string_get_cstr(model->text));
}

static int32_t
    gui_button_draw_portrait(Canvas* canvas, WidgetElement* element, int32_t y, int32_t bottom) {
    UNUSED(bottom);
    gui_button_draw_portrait_row(canvas, element, y);
    return y + KINETIC_PORTRAIT_BUTTON_H + KINETIC_PORTRAIT_BUTTON_GAP;
}

static void gui_button_draw(Canvas* canvas, WidgetElement* element) {
    furi_assert(canvas);
    furi_assert(element);
    GuiButtonModel* model = element->model;

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    if(kinetic_portrait_is_vertical(canvas)) {
        // Portrait: widget.c stacks the button rows; this is a fallback slot
        // used only if the element is drawn outside of that stack.
        gui_button_draw_portrait_row(canvas, element, -1);
        return;
    }

    if(model->button_type == GuiButtonTypeLeft) {
        elements_button_left(canvas, furi_string_get_cstr(model->text));
    } else if(model->button_type == GuiButtonTypeRight) {
        elements_button_right(canvas, furi_string_get_cstr(model->text));
    } else if(model->button_type == GuiButtonTypeCenter) {
        elements_button_center(canvas, furi_string_get_cstr(model->text));
    }
}

static bool gui_button_input(InputEvent* event, WidgetElement* element) {
    GuiButtonModel* model = element->model;
    bool consumed = false;

    if(model->callback == NULL) return consumed;

    if((model->button_type == GuiButtonTypeLeft) && (event->key == InputKeyLeft)) {
        model->callback(model->button_type, event->type, model->context);
        consumed = true;
    } else if((model->button_type == GuiButtonTypeRight) && (event->key == InputKeyRight)) {
        model->callback(model->button_type, event->type, model->context);
        consumed = true;
    } else if((model->button_type == GuiButtonTypeCenter) && (event->key == InputKeyOk)) {
        model->callback(model->button_type, event->type, model->context);
        consumed = true;
    }

    return consumed;
}

static void gui_button_free(WidgetElement* gui_button) {
    furi_assert(gui_button);

    GuiButtonModel* model = gui_button->model;
    furi_string_free(model->text);
    free(gui_button->model);
    free(gui_button);
}

WidgetElement* widget_element_button_create(
    GuiButtonType button_type,
    const char* text,
    ButtonCallback callback,
    void* context) {
    // Allocate and init model
    GuiButtonModel* model = malloc(sizeof(GuiButtonModel));
    model->button_type = button_type;
    model->callback = callback;
    model->context = context;
    model->text = furi_string_alloc_set(text);

    // Allocate and init Element
    WidgetElement* gui_button = malloc(sizeof(WidgetElement));
    gui_button->parent = NULL;
    gui_button->input = gui_button_input;
    gui_button->draw = gui_button_draw;
    gui_button->draw_portrait = gui_button_draw_portrait;
    gui_button->free = gui_button_free;
    gui_button->model = model;

    return gui_button;
} //-V773
