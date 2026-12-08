#include "submenu.h"

#include <gui/elements.h>
#include <furi.h>
#include <m-array.h>
#include "kinetic_portrait.h"

struct Submenu {
    View* view;
};

typedef struct {
    FuriString* label;
    uint32_t index;
    union {
        SubmenuItemCallback callback;
        SubmenuItemCallbackEx callback_ex;
    };
    void* callback_context;
    bool has_extended_events;
} SubmenuItem;

static void SubmenuItem_init(SubmenuItem* item) {
    item->label = furi_string_alloc();
    item->index = 0;
    item->callback = NULL;
    item->callback_context = NULL;
}

static void SubmenuItem_init_set(SubmenuItem* item, const SubmenuItem* src) {
    item->label = furi_string_alloc_set(src->label);
    item->index = src->index;
    item->callback = src->callback;
    item->callback_context = src->callback_context;
}

static void SubmenuItem_set(SubmenuItem* item, const SubmenuItem* src) {
    furi_string_set(item->label, src->label);
    item->index = src->index;
    item->callback = src->callback;
    item->callback_context = src->callback_context;
}

static void SubmenuItem_clear(SubmenuItem* item) {
    furi_string_free(item->label);
}

ARRAY_DEF(
    SubmenuItemArray,
    SubmenuItem,
    (INIT(API_2(SubmenuItem_init)),
     SET(API_6(SubmenuItem_set)),
     INIT_SET(API_6(SubmenuItem_init_set)),
     CLEAR(API_2(SubmenuItem_clear))))

typedef struct {
    SubmenuItemArray_t items;
    FuriString* header;
    size_t position;
    size_t window_position;
} SubmenuModel;

static void submenu_process_up(Submenu* submenu);
static void submenu_process_down(Submenu* submenu);
static void submenu_process_ok(Submenu* submenu, InputType input_type);

// KineticOS portrait list (64 x 128): Kinetic UI Kit title + rule, radius 4
// focus pills, thin scroll track on the right edge.
#define SUBMENU_ROW_PITCH      (16)
#define SUBMENU_ROW_Y_HEADER   (19)
#define SUBMENU_ROW_Y_NO_TITLE (4)
#define SUBMENU_ROWS_HEADER    (6)
#define SUBMENU_ROWS_NO_TITLE  (7)
#define SUBMENU_LABEL_X        (8)
#define SUBMENU_LABEL_WIDTH    (51)
#define SUBMENU_TRACK_X        (62)
#define SUBMENU_ITEMS_ON_SCREEN(model) \
    (furi_string_empty((model)->header) ? SUBMENU_ROWS_NO_TITLE : SUBMENU_ROWS_HEADER)

static void submenu_draw_scrollbar(
    Canvas* canvas,
    int32_t top,
    size_t rows,
    size_t window_position,
    size_t count) {
    if(count <= rows) return;
    const int32_t track_h = (int32_t)rows * SUBMENU_ROW_PITCH - 1;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 0; y < track_h; y += 2) {
        canvas_draw_dot(canvas, SUBMENU_TRACK_X + 1, top + y);
    }
    int32_t thumb_h = track_h * (int32_t)rows / (int32_t)count;
    if(thumb_h < 6) thumb_h = 6;
    const size_t max_scroll = count - rows;
    const size_t scroll = window_position > max_scroll ? max_scroll : window_position;
    const int32_t thumb_y = top + (track_h - thumb_h) * (int32_t)scroll / (int32_t)max_scroll;
    canvas_draw_box(canvas, SUBMENU_TRACK_X, thumb_y, 2, thumb_h);
}

static void submenu_view_draw_callback(Canvas* canvas, void* _model) {
    SubmenuModel* model = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    const bool has_header = !furi_string_empty(model->header);
    if(has_header) {
        kinetic_portrait_header(canvas, furi_string_get_cstr(model->header));
    }

    const int32_t top = has_header ? SUBMENU_ROW_Y_HEADER : SUBMENU_ROW_Y_NO_TITLE;
    const size_t items_on_screen = SUBMENU_ITEMS_ON_SCREEN(model);
    FuriString* disp_str = furi_string_alloc();

    size_t position = 0;
    SubmenuItemArray_it_t it;
    for(SubmenuItemArray_it(it, model->items); !SubmenuItemArray_end_p(it);
        SubmenuItemArray_next(it)) {
        const size_t item_position = position - model->window_position;

        if(item_position < items_on_screen) {
            const int32_t y = top + (int32_t)item_position * SUBMENU_ROW_PITCH;
            canvas_set_color(canvas, ColorBlack);
            if(position == model->position) {
                canvas_draw_rbox(canvas, 3, y, 58, SUBMENU_ROW_PITCH - 1, 4);
                canvas_set_color(canvas, ColorWhite);
            }

            furi_string_set(disp_str, SubmenuItemArray_cref(it)->label);
            canvas_set_font(canvas, FontPrimary);
            if(canvas_string_width(canvas, furi_string_get_cstr(disp_str)) >
               SUBMENU_LABEL_WIDTH) {
                canvas_set_font(canvas, FontSecondary);
                elements_string_fit_width(canvas, disp_str, SUBMENU_LABEL_WIDTH);
            }
            canvas_draw_str_aligned(
                canvas,
                SUBMENU_LABEL_X,
                y + 7,
                AlignLeft,
                AlignCenter,
                furi_string_get_cstr(disp_str));
        }

        position++;
    }
    furi_string_free(disp_str);

    submenu_draw_scrollbar(
        canvas,
        top,
        items_on_screen,
        model->window_position,
        SubmenuItemArray_size(model->items));
}

static bool submenu_view_input_callback(InputEvent* event, void* context) {
    Submenu* submenu = context;
    furi_assert(submenu);
    bool consumed = false;

    if(event->key == InputKeyOk) {
        consumed = true;
        submenu_process_ok(submenu, event->type);
    } else if(event->type == InputTypeShort) {
        switch(event->key) {
        case InputKeyUp:
            consumed = true;
            submenu_process_up(submenu);
            break;
        case InputKeyDown:
            consumed = true;
            submenu_process_down(submenu);
            break;
        default:
            break;
        }
    } else if(event->type == InputTypeRepeat) {
        if(event->key == InputKeyUp) {
            consumed = true;
            submenu_process_up(submenu);
        } else if(event->key == InputKeyDown) {
            consumed = true;
            submenu_process_down(submenu);
        }
    }

    return consumed;
}

Submenu* submenu_alloc(void) {
    Submenu* submenu = malloc(sizeof(Submenu));
    submenu->view = view_alloc();
    // KineticOS: portrait list, follows the launcher wide flag
    view_set_orientation(submenu->view, ViewOrientationVertical);
    view_set_adaptive(submenu->view, true);
    view_set_context(submenu->view, submenu);
    view_allocate_model(submenu->view, ViewModelTypeLocking, sizeof(SubmenuModel));
    view_set_draw_callback(submenu->view, submenu_view_draw_callback);
    view_set_input_callback(submenu->view, submenu_view_input_callback);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            SubmenuItemArray_init(model->items);
            model->position = 0;
            model->window_position = 0;
            model->header = furi_string_alloc();
        },
        true);

    return submenu;
}

void submenu_free(Submenu* submenu) {
    furi_check(submenu);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            furi_string_free(model->header);
            SubmenuItemArray_clear(model->items);
        },
        true);
    view_free(submenu->view);
    free(submenu);
}

View* submenu_get_view(Submenu* submenu) {
    furi_check(submenu);
    return submenu->view;
}

void submenu_add_item(
    Submenu* submenu,
    const char* label,
    uint32_t index,
    SubmenuItemCallback callback,
    void* callback_context) {
    SubmenuItem* item = NULL;
    furi_check(label);
    furi_check(submenu);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            item = SubmenuItemArray_push_new(model->items);
            furi_string_set_str(item->label, label);
            item->index = index;
            item->callback = callback;
            item->callback_context = callback_context;
            item->has_extended_events = false;
        },
        true);
}

void submenu_add_item_ex(
    Submenu* submenu,
    const char* label,
    uint32_t index,
    SubmenuItemCallbackEx callback,
    void* callback_context) {
    SubmenuItem* item = NULL;
    furi_check(label);
    furi_check(submenu);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            item = SubmenuItemArray_push_new(model->items);
            furi_string_set_str(item->label, label);
            item->index = index;
            item->callback_ex = callback;
            item->callback_context = callback_context;
            item->has_extended_events = true;
        },
        true);
}

void submenu_change_item_label(Submenu* submenu, uint32_t index, const char* label) {
    furi_check(submenu);
    furi_check(label);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            SubmenuItemArray_it_t it;
            for(SubmenuItemArray_it(it, model->items); !SubmenuItemArray_end_p(it);
                SubmenuItemArray_next(it)) {
                if(index == SubmenuItemArray_cref(it)->index) {
                    furi_string_set_str(SubmenuItemArray_cref(it)->label, label);
                    break;
                }
            }
        },
        true);
}

void submenu_reset(Submenu* submenu) {
    furi_check(submenu);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            SubmenuItemArray_reset(model->items);
            model->position = 0;
            model->window_position = 0;
            furi_string_reset(model->header);
        },
        true);
}

uint32_t submenu_get_selected_item(Submenu* submenu) {
    furi_check(submenu);

    uint32_t selected_item_index = 0;

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            if(model->position < SubmenuItemArray_size(model->items)) {
                const SubmenuItem* item = SubmenuItemArray_cget(model->items, model->position);
                selected_item_index = item->index;
            }
        },
        false);

    return selected_item_index;
}

void submenu_set_selected_item(Submenu* submenu, uint32_t index) {
    furi_check(submenu);
    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            size_t position = 0;
            SubmenuItemArray_it_t it;
            for(SubmenuItemArray_it(it, model->items); !SubmenuItemArray_end_p(it);
                SubmenuItemArray_next(it)) {
                if(index == SubmenuItemArray_cref(it)->index) {
                    break;
                }
                position++;
            }

            const size_t items_size = SubmenuItemArray_size(model->items);

            if(position >= items_size) {
                position = 0;
            }

            model->position = position;
            model->window_position = position;

            if(model->window_position > 0) {
                model->window_position -= 1;
            }

            const size_t items_on_screen = SUBMENU_ITEMS_ON_SCREEN(model);

            if(items_size <= items_on_screen) {
                model->window_position = 0;
            } else {
                const size_t pos = items_size - items_on_screen;
                if(model->window_position > pos) {
                    model->window_position = pos;
                }
            }
        },
        true);
}

void submenu_process_up(Submenu* submenu) {
    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            const size_t items_on_screen = SUBMENU_ITEMS_ON_SCREEN(model);
            const size_t items_size = SubmenuItemArray_size(model->items);

            if(model->position > 0) {
                model->position--;
                if((model->position == model->window_position) && (model->window_position > 0)) {
                    model->window_position--;
                }
            } else {
                model->position = items_size - 1;
                if(model->position > items_on_screen - 1) {
                    model->window_position = model->position - (items_on_screen - 1);
                }
            }
        },
        true);
}

void submenu_process_down(Submenu* submenu) {
    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            const size_t items_on_screen = SUBMENU_ITEMS_ON_SCREEN(model);
            const size_t items_size = SubmenuItemArray_size(model->items);

            if(model->position < items_size - 1) {
                model->position++;
                if((model->position - model->window_position > items_on_screen - 2) &&
                   (model->window_position < items_size - items_on_screen)) {
                    model->window_position++;
                }
            } else {
                model->position = 0;
                model->window_position = 0;
            }
        },
        true);
}

void submenu_process_ok(Submenu* submenu, InputType input_type) {
    SubmenuItem* item = NULL;

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            const size_t items_size = SubmenuItemArray_size(model->items);
            if(model->position < items_size) {
                item = SubmenuItemArray_get(model->items, model->position);
            }
        },
        true);

    if(!item) return;

    if(!item->has_extended_events && input_type == InputTypeShort && item->callback) {
        item->callback(item->callback_context, item->index);
    } else if(item->has_extended_events && item->callback_ex) {
        item->callback_ex(item->callback_context, input_type, item->index);
    }
}

void submenu_set_header(Submenu* submenu, const char* header) {
    furi_check(submenu);

    with_view_model(
        submenu->view,
        SubmenuModel * model,
        {
            if(header == NULL) {
                furi_string_reset(model->header);
            } else {
                furi_string_set_str(model->header, header);
            }
        },
        true);
}
