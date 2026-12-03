#include "widget_element_i.h"
#include "../kinetic_portrait.h"

typedef struct {
    uint8_t x;
    uint8_t y;
    const Icon* icon;
} GuiIconModel;

static void gui_icon_draw(Canvas* canvas, WidgetElement* element) {
    furi_assert(canvas);
    furi_assert(element);
    GuiIconModel* model = element->model;

    if(model->icon) {
        canvas_draw_icon(canvas, model->x, model->y, model->icon);
    }
}

// Reflow keeps small glyphs only; large landscape artwork is dropped.
#define GUI_ICON_PORTRAIT_MAX_W (48)
#define GUI_ICON_PORTRAIT_MAX_H (40)

static int32_t
    gui_icon_draw_portrait(Canvas* canvas, WidgetElement* element, int32_t y, int32_t bottom) {
    GuiIconModel* model = element->model;
    if(!model->icon) return y;
    const int32_t width = icon_get_width(model->icon);
    const int32_t height = icon_get_height(model->icon);
    if(width > GUI_ICON_PORTRAIT_MAX_W || height > GUI_ICON_PORTRAIT_MAX_H) return y;
    if(y + height > bottom) return y;
    canvas_draw_icon(canvas, KINETIC_PORTRAIT_CENTER - width / 2, y, model->icon);
    return y + height + 2;
}

static void gui_icon_free(WidgetElement* gui_icon) {
    furi_assert(gui_icon);

    free(gui_icon->model);
    free(gui_icon);
}

WidgetElement* widget_element_icon_create(uint8_t x, uint8_t y, const Icon* icon) {
    furi_assert(icon);

    // Allocate and init model
    GuiIconModel* model = malloc(sizeof(GuiIconModel));
    model->x = x;
    model->y = y;
    model->icon = icon;

    // Allocate and init Element
    WidgetElement* gui_icon = malloc(sizeof(WidgetElement));
    gui_icon->parent = NULL;
    gui_icon->input = NULL;
    gui_icon->draw = gui_icon_draw;
    gui_icon->draw_portrait = gui_icon_draw_portrait;
    gui_icon->free = gui_icon_free;
    gui_icon->model = model;

    return gui_icon;
}
