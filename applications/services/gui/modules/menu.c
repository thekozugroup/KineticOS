#include "menu.h"

#include <gui/elements.h>
#include <assets_icons.h>
#include <furi.h>
#include <m-array.h>

struct Menu {
    View* view;
};

typedef struct {
    const char* label;
    IconAnimation* icon;
    uint32_t index;
    MenuItemCallback callback;
    void* callback_context;
} MenuItem;

ARRAY_DEF(MenuItemArray, MenuItem, M_POD_OPLIST); //-V658

#define M_OPL_MenuItemArray_t() ARRAY_OPLIST(MenuItemArray, M_POD_OPLIST)

typedef struct {
    MenuItemArray_t items;
    size_t position;
} MenuModel;

static void menu_process_up(Menu* menu);
static void menu_process_down(Menu* menu);
static void menu_process_ok(Menu* menu);

// KineticOS portrait menu (64 x 128): seven 17 px rows, focused row as a
// radius 4 pill. Long lists wrap around with the focus kept in the middle.
#define MENU_ROWS      (7)
#define MENU_ROW_PITCH (17)
#define MENU_ROW_Y     (4)
#define MENU_ICON_X    (6)
#define MENU_LABEL_X   (22)
#define MENU_LABEL_W   (36)

static void menu_draw_callback(Canvas* canvas, void* _model) {
    MenuModel* model = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    const size_t position = model->position;
    const size_t items_count = MenuItemArray_size(model->items);
    if(!items_count) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 32, 64, AlignCenter, AlignCenter, "Empty");
        return;
    }

    const bool wrap = items_count > MENU_ROWS;
    const size_t rows = wrap ? MENU_ROWS : items_count;
    const size_t first = wrap ? (position + items_count - MENU_ROWS / 2) % items_count : 0;
    FuriString* label = furi_string_alloc();

    for(size_t row = 0; row < rows; row++) {
        const size_t index = (first + row) % items_count;
        const MenuItem* item = MenuItemArray_cget(model->items, index);
        const int32_t y = MENU_ROW_Y + (int32_t)row * MENU_ROW_PITCH;
        const bool focused = index == position;

        canvas_set_color(canvas, ColorBlack);
        if(focused) {
            canvas_draw_rbox(canvas, 2, y, 60, MENU_ROW_PITCH - 1, 4);
            canvas_set_color(canvas, ColorWhite);
        }

        if(item->icon) {
            const int32_t icon_h = icon_animation_get_height(item->icon);
            const int32_t icon_w = icon_animation_get_width(item->icon);
            if(icon_w <= 14 && icon_h <= 14) {
                canvas_draw_icon_animation(
                    canvas, MENU_ICON_X, y + (MENU_ROW_PITCH - 1 - icon_h) / 2, item->icon);
            }
        }

        furi_string_set(label, item->label ? item->label : "");
        canvas_set_font(canvas, focused ? FontPrimary : FontSecondary);
        if(canvas_string_width(canvas, furi_string_get_cstr(label)) > MENU_LABEL_W) {
            canvas_set_font(canvas, FontSecondary);
            elements_string_fit_width(canvas, label, MENU_LABEL_W);
        }
        canvas_draw_str_aligned(
            canvas,
            MENU_LABEL_X,
            y + (MENU_ROW_PITCH - 1) / 2,
            AlignLeft,
            AlignCenter,
            furi_string_get_cstr(label));
    }

    furi_string_free(label);
    canvas_set_color(canvas, ColorBlack);
}

static bool menu_input_callback(InputEvent* event, void* context) {
    Menu* menu = context;
    bool consumed = false;

    if(event->type == InputTypeShort) {
        if(event->key == InputKeyUp) {
            consumed = true;
            menu_process_up(menu);
        } else if(event->key == InputKeyDown) {
            consumed = true;
            menu_process_down(menu);
        } else if(event->key == InputKeyOk) {
            consumed = true;
            menu_process_ok(menu);
        }
    } else if(event->type == InputTypeRepeat) {
        if(event->key == InputKeyUp) {
            consumed = true;
            menu_process_up(menu);
        } else if(event->key == InputKeyDown) {
            consumed = true;
            menu_process_down(menu);
        }
    }

    return consumed;
}

static void menu_enter(void* context) {
    Menu* menu = context;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(MenuItemArray_size(model->items)) {
                MenuItem* item = MenuItemArray_get(model->items, model->position);
                icon_animation_start(item->icon);
            }
        },
        false);
}

static void menu_exit(void* context) {
    Menu* menu = context;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(MenuItemArray_size(model->items)) {
                MenuItem* item = MenuItemArray_get(model->items, model->position);
                icon_animation_stop(item->icon);
            }
        },
        false);
}

Menu* menu_alloc(void) {
    Menu* menu = malloc(sizeof(Menu));
    menu->view = view_alloc();
    // KineticOS: portrait menu, follows the launcher wide flag
    view_set_orientation(menu->view, ViewOrientationVertical);
    view_set_adaptive(menu->view, true);
    view_set_context(menu->view, menu);
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(MenuModel));
    view_set_draw_callback(menu->view, menu_draw_callback);
    view_set_input_callback(menu->view, menu_input_callback);
    view_set_enter_callback(menu->view, menu_enter);
    view_set_exit_callback(menu->view, menu_exit);

    with_view_model(
        menu->view,
        MenuModel * model,
        {
            MenuItemArray_init(model->items);
            model->position = 0;
        },
        true);

    return menu;
}

void menu_free(Menu* menu) {
    furi_check(menu);

    menu_reset(menu);
    with_view_model(menu->view, MenuModel * model, { MenuItemArray_clear(model->items); }, false);
    view_free(menu->view);

    free(menu);
}

View* menu_get_view(Menu* menu) {
    furi_check(menu);
    return menu->view;
}

void menu_add_item(
    Menu* menu,
    const char* label,
    const Icon* icon,
    uint32_t index,
    MenuItemCallback callback,
    void* context) {
    furi_check(menu);
    furi_check(label);

    MenuItem* item = NULL;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            item = MenuItemArray_push_new(model->items);
            item->label = label;
            item->icon = icon ? icon_animation_alloc(icon) : icon_animation_alloc(&A_Plugins_14);
            view_tie_icon_animation(menu->view, item->icon);
            item->index = index;
            item->callback = callback;
            item->callback_context = context;
        },
        true);
}

void menu_reset(Menu* menu) {
    furi_check(menu);
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            for
                M_EACH(item, model->items, MenuItemArray_t) {
                    icon_animation_stop(item->icon);
                    icon_animation_free(item->icon);
                }

            MenuItemArray_reset(model->items);
            model->position = 0;
        },
        true);
}

void menu_set_selected_item(Menu* menu, uint32_t index) {
    furi_check(menu);

    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(index < MenuItemArray_size(model->items)) {
                model->position = index;
            }
        },
        true);
}

static void menu_process_up(Menu* menu) {
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(MenuItemArray_size(model->items)) {
                MenuItem* item = MenuItemArray_get(model->items, model->position);
                icon_animation_stop(item->icon);

                if(model->position > 0) {
                    model->position--;
                } else {
                    model->position = MenuItemArray_size(model->items) - 1;
                }

                item = MenuItemArray_get(model->items, model->position);
                icon_animation_start(item->icon);
            }
        },
        true);
}

static void menu_process_down(Menu* menu) {
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(MenuItemArray_size(model->items)) {
                MenuItem* item = MenuItemArray_get(model->items, model->position);
                icon_animation_stop(item->icon);

                if(model->position < MenuItemArray_size(model->items) - 1) {
                    model->position++;
                } else {
                    model->position = 0;
                }

                item = MenuItemArray_get(model->items, model->position);
                icon_animation_start(item->icon);
            }
        },
        true);
}

static void menu_process_ok(Menu* menu) {
    MenuItem* item = NULL;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(MenuItemArray_size(model->items)) {
                item = MenuItemArray_get(model->items, model->position);
            }
        },
        true);
    if(item && item->callback) {
        item->callback(item->callback_context, item->index);
    }
}
