#include "widget.h"
#include "widget_elements/widget_element_i.h"
#include <furi.h>
#include <m-array.h>
#include <string.h>
#include "kinetic_portrait.h"

ARRAY_DEF(ElementArray, WidgetElement*, M_PTR_OPLIST); // NOLINT

struct Widget {
    View* view;
    void* context;
};

typedef struct {
    ElementArray_t element;
    // KineticOS: element coordinates assume a 128 x 64 canvas
    bool landscape;
    // KineticOS: element coordinates reach below y = 64, authored for portrait
    bool portrait;
} GuiWidgetModel;

#define WIDGET_REFLOW_MAX_ELEMENTS (32)
#define WIDGET_LANDSCAPE_EDGE      (64)
// Rough FontSecondary advance used to judge string widths before drawing
#define WIDGET_CHAR_WIDTH_ESTIMATE (5)

static void gui_widget_draw_portrait_buttons(Canvas* canvas, GuiWidgetModel* model) {
    const GuiButtonType order[] = {GuiButtonTypeLeft, GuiButtonTypeCenter, GuiButtonTypeRight};
    size_t count = 0;
    ElementArray_it_t it;
    for(ElementArray_it(it, model->element); !ElementArray_end_p(it); ElementArray_next(it)) {
        if((*ElementArray_ref(it))->is_button) count++;
    }
    if(!count) return;

    int32_t y = (int32_t)canvas_height(canvas) - kinetic_portrait_buttons_height(count) +
                KINETIC_PORTRAIT_BUTTON_GAP;
    for(size_t i = 0; i < COUNT_OF(order); i++) {
        for(ElementArray_it(it, model->element); !ElementArray_end_p(it);
            ElementArray_next(it)) {
            WidgetElement* element = *ElementArray_ref(it);
            if(!element->is_button || element->button_type != order[i]) continue;
            if(element->draw_portrait) {
                y = element->draw_portrait(canvas, element, y, canvas_height(canvas));
            }
        }
    }
}

// Landscape content on the portrait canvas: stack elements in reading order
// down the 64 px column, buttons as pill rows at the bottom.
static void gui_widget_draw_reflow(Canvas* canvas, GuiWidgetModel* model) {
    WidgetElement* items[WIDGET_REFLOW_MAX_ELEMENTS];
    size_t count = 0;
    size_t buttons = 0;

    ElementArray_it_t it;
    for(ElementArray_it(it, model->element); !ElementArray_end_p(it); ElementArray_next(it)) {
        WidgetElement* element = *ElementArray_ref(it);
        if(element->is_button) {
            buttons++;
            continue;
        }
        if(!element->draw_portrait || count >= WIDGET_REFLOW_MAX_ELEMENTS) continue;
        // Stable insertion by authored (y, x)
        size_t pos = count;
        while(pos > 0 && (items[pos - 1]->origin_y > element->origin_y ||
                          (items[pos - 1]->origin_y == element->origin_y &&
                           items[pos - 1]->origin_x > element->origin_x))) {
            items[pos] = items[pos - 1];
            pos--;
        }
        items[pos] = element;
        count++;
    }

    const int32_t bottom = (int32_t)canvas_height(canvas) -
                           kinetic_portrait_buttons_height(buttons) - (buttons ? 1 : 0);
    int32_t y = 3;
    canvas_set_color(canvas, ColorBlack);
    for(size_t i = 0; i < count && y < bottom - 6; i++) {
        y = items[i]->draw_portrait(canvas, items[i], y, bottom);
        canvas_set_color(canvas, ColorBlack);
    }

    gui_widget_draw_portrait_buttons(canvas, model);
}

static void gui_widget_view_draw_callback(Canvas* canvas, void* _model) {
    GuiWidgetModel* model = _model;
    canvas_clear(canvas);

    const bool vertical = kinetic_portrait_is_vertical(canvas);
    if(vertical && model->landscape && !model->portrait) {
        gui_widget_draw_reflow(canvas, model);
        return;
    }

    // Draw all elements
    ElementArray_it_t it;
    ElementArray_it(it, model->element);
    while(!ElementArray_end_p(it)) {
        WidgetElement* element = *ElementArray_ref(it);
        if(element->draw != NULL && !(vertical && element->is_button)) {
            element->draw(canvas, element);
        }
        ElementArray_next(it);
    }

    if(vertical) gui_widget_draw_portrait_buttons(canvas, model);
}

static bool gui_widget_view_input_callback(InputEvent* event, void* context) {
    Widget* widget = context;
    bool consumed = false;

    // Call all Widget Elements input handlers
    with_view_model(
        widget->view,
        GuiWidgetModel * model,
        {
            ElementArray_it_t it;
            ElementArray_it(it, model->element);
            while(!ElementArray_end_p(it)) {
                WidgetElement* element = *ElementArray_ref(it);
                if(element->input != NULL) {
                    consumed |= element->input(event, element);
                }
                ElementArray_next(it);
            }
        },
        true);

    return consumed;
}

Widget* widget_alloc(void) {
    Widget* widget = malloc(sizeof(Widget));
    widget->view = view_alloc();
    // KineticOS: every widget renders on the 64 x 128 portrait canvas.
    // Landscape-authored content is reflowed at draw time.
    view_set_orientation(widget->view, ViewOrientationVertical);
    view_set_context(widget->view, widget);
    view_allocate_model(widget->view, ViewModelTypeLocking, sizeof(GuiWidgetModel));
    view_set_draw_callback(widget->view, gui_widget_view_draw_callback);
    view_set_input_callback(widget->view, gui_widget_view_input_callback);

    with_view_model(
        widget->view, GuiWidgetModel * model, { ElementArray_init(model->element); }, true);

    return widget;
}

void widget_reset(Widget* widget) {
    furi_check(widget);

    with_view_model(
        widget->view,
        GuiWidgetModel * model,
        {
            ElementArray_it_t it;
            ElementArray_it(it, model->element);
            while(!ElementArray_end_p(it)) {
                WidgetElement* element = *ElementArray_ref(it);
                furi_assert(element->free);
                element->free(element);
                ElementArray_next(it);
            }
            ElementArray_reset(model->element);
            model->landscape = false;
            model->portrait = false;
        },
        true);
}

void widget_free(Widget* widget) {
    furi_check(widget);
    // Free all elements
    widget_reset(widget);
    // Free elements container
    with_view_model(
        widget->view, GuiWidgetModel * model, { ElementArray_clear(model->element); }, true);

    view_free(widget->view);
    free(widget);
}

View* widget_get_view(Widget* widget) {
    furi_check(widget);
    return widget->view;
}

/** Record the authored box of an element and classify the widget content.
 *  right/bottom are exclusive edges in landscape (128 x 64) coordinates. */
static void widget_add_element_at(
    Widget* widget,
    WidgetElement* element,
    int32_t x,
    int32_t y,
    int32_t right,
    int32_t bottom) {
    furi_assert(widget);
    furi_assert(element);

    element->origin_x = x < 0 ? 0 : (x > UINT8_MAX ? UINT8_MAX : x);
    element->origin_y = y < 0 ? 0 : (y > UINT8_MAX ? UINT8_MAX : y);

    with_view_model(
        widget->view,
        GuiWidgetModel * model,
        {
            element->parent = widget;
            if(!element->is_button) {
                if(right > WIDGET_LANDSCAPE_EDGE + 4 || x >= WIDGET_LANDSCAPE_EDGE) {
                    model->landscape = true;
                }
                if(bottom > WIDGET_LANDSCAPE_EDGE + 1) model->portrait = true;
            }
            ElementArray_push_back(model->element, element);
        },
        true);
}

static void widget_add_element(Widget* widget, WidgetElement* element) {
    widget_add_element_at(widget, element, 0, 0, 0, 0);
}

/** Horizontal extent estimate of a (multiline) string */
static void widget_string_extent(
    int32_t x,
    Align horizontal,
    const char* text,
    int32_t* left,
    int32_t* right) {
    size_t longest = 0;
    size_t current = 0;
    for(const char* c = text; *c; c++) {
        if(*c == '\n') {
            current = 0;
        } else if(++current > longest) {
            longest = current;
        }
    }
    const int32_t width = (int32_t)longest * WIDGET_CHAR_WIDTH_ESTIMATE;
    if(horizontal == AlignCenter) {
        *left = x - width / 2;
    } else if(horizontal == AlignRight) {
        *left = x - width;
    } else {
        *left = x;
    }
    *right = *left + width;
}

static void widget_add_string_at(
    Widget* widget,
    WidgetElement* element,
    uint8_t x,
    uint8_t y,
    Align horizontal,
    const char* text) {
    int32_t left = 0;
    int32_t right = 0;
    widget_string_extent(x, horizontal, text, &left, &right);
    // A centered or right aligned anchor past the portrait middle is landscape
    if(horizontal == AlignCenter && x >= 48) right = WIDGET_LANDSCAPE_EDGE + 8;
    if(horizontal == AlignRight && x >= WIDGET_LANDSCAPE_EDGE) right = x;
    widget_add_element_at(widget, element, left < 0 ? 0 : left, y, right, y);
}

void widget_add_string_multiline_element(
    Widget* widget,
    uint8_t x,
    uint8_t y,
    Align horizontal,
    Align vertical,
    Font font,
    const char* text) {
    furi_check(widget);
    WidgetElement* string_multiline_element =
        widget_element_string_multiline_create(x, y, horizontal, vertical, font, text);
    widget_add_string_at(widget, string_multiline_element, x, y, horizontal, text);
}

void widget_add_string_element(
    Widget* widget,
    uint8_t x,
    uint8_t y,
    Align horizontal,
    Align vertical,
    Font font,
    const char* text) {
    furi_check(widget);
    WidgetElement* string_element =
        widget_element_string_create(x, y, horizontal, vertical, font, text);
    widget_add_string_at(widget, string_element, x, y, horizontal, text);
}

void widget_add_text_box_element(
    Widget* widget,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    Align horizontal,
    Align vertical,
    const char* text,
    bool strip_to_dots) {
    furi_check(widget);
    WidgetElement* text_box_element = widget_element_text_box_create(
        x, y, width, height, horizontal, vertical, text, strip_to_dots);
    widget_add_element_at(widget, text_box_element, x, y, x + width, y + height);
}

void widget_add_text_scroll_element(
    Widget* widget,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    const char* text) {
    furi_check(widget);
    WidgetElement* text_scroll_element =
        widget_element_text_scroll_create(x, y, width, height, text);
    widget_add_element_at(widget, text_scroll_element, x, y, x + width, y + height);
}

void widget_add_button_element(
    Widget* widget,
    GuiButtonType button_type,
    const char* text,
    ButtonCallback callback,
    void* context) {
    furi_check(widget);
    WidgetElement* button_element =
        widget_element_button_create(button_type, text, callback, context);
    button_element->is_button = true;
    button_element->button_type = button_type;
    widget_add_element(widget, button_element);
}

void widget_add_icon_element(Widget* widget, uint8_t x, uint8_t y, const Icon* icon) {
    furi_check(widget);
    furi_check(icon);
    WidgetElement* icon_element = widget_element_icon_create(x, y, icon);
    widget_add_element_at(
        widget, icon_element, x, y, x + icon_get_width(icon), y + icon_get_height(icon));
}

void widget_add_rect_element(
    Widget* widget,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    uint8_t radius,
    bool fill) {
    furi_check(widget);
    WidgetElement* rect_element = widget_element_rect_create(x, y, width, height, radius, fill);
    widget_add_element_at(widget, rect_element, x, y, x + width, y + height);
}

void widget_add_circle_element(Widget* widget, uint8_t x, uint8_t y, uint8_t radius, bool fill) {
    furi_check(widget);
    WidgetElement* circle_element = widget_element_circle_create(x, y, radius, fill);
    widget_add_element_at(widget, circle_element, x - radius, y - radius, x + radius, y + radius);
}

void widget_add_line_element(Widget* widget, uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2) {
    furi_check(widget);
    WidgetElement* line_element = widget_element_line_create(x1, y1, x2, y2);
    widget_add_element_at(
        widget, line_element, MIN(x1, x2), MIN(y1, y2), MAX(x1, x2) + 1, MAX(y1, y2) + 1);
}
