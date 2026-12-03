#include "kinetic_list.h"

#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>

#define KINETIC_LIST_ROWS        (5)
#define KINETIC_LIST_ROW_Y       (22)
#define KINETIC_LIST_ROW_PITCH   (16)
#define KINETIC_LIST_LABEL_X     (8)
#define KINETIC_LIST_LABEL_WIDTH (51)

#define KINETIC_LIST_TRACK_X     (62)
#define KINETIC_LIST_TRACK_Y     (KINETIC_LIST_ROW_Y)
#define KINETIC_LIST_TRACK_H     (KINETIC_LIST_ROWS * KINETIC_LIST_ROW_PITCH - 1)
#define KINETIC_LIST_THUMB_MIN_H (6)

struct KineticList {
    View* view;
    KineticListCallback callback;
    void* context;
};

typedef struct {
    FuriString* title;
    FuriString* empty_header;
    FuriString* empty_body;
    FuriString* scratch; // Draw-time buffer, allocated once so drawing never mallocs
    FuriString* items[KINETIC_LIST_MAX_ITEMS];
    size_t count;
    size_t selected;
    size_t scroll;
} KineticListModel;

static void kinetic_list_fix_scroll(KineticListModel* model) {
    if(model->selected < model->scroll) {
        model->scroll = model->selected;
    } else if(model->selected >= model->scroll + KINETIC_LIST_ROWS) {
        model->scroll = model->selected - KINETIC_LIST_ROWS + 1;
    }
    const size_t max_scroll = model->count > KINETIC_LIST_ROWS ? model->count - KINETIC_LIST_ROWS :
                                                                 0;
    if(model->scroll > max_scroll) model->scroll = max_scroll;
}

static void kinetic_list_draw_scrollbar(Canvas* canvas, const KineticListModel* model) {
    if(model->count <= KINETIC_LIST_ROWS) return;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 0; y < KINETIC_LIST_TRACK_H; y += 2) {
        canvas_draw_dot(canvas, KINETIC_LIST_TRACK_X + 1, KINETIC_LIST_TRACK_Y + y);
    }
    int32_t thumb_h = KINETIC_LIST_TRACK_H * KINETIC_LIST_ROWS / (int32_t)model->count;
    if(thumb_h < KINETIC_LIST_THUMB_MIN_H) thumb_h = KINETIC_LIST_THUMB_MIN_H;
    const size_t max_scroll = model->count - KINETIC_LIST_ROWS;
    const size_t scroll = model->scroll > max_scroll ? max_scroll : model->scroll;
    const int32_t thumb_y = KINETIC_LIST_TRACK_Y + (KINETIC_LIST_TRACK_H - thumb_h) *
                                                       (int32_t)scroll / (int32_t)max_scroll;
    canvas_draw_box(canvas, KINETIC_LIST_TRACK_X, thumb_y, 2, thumb_h);
}

// One row: 58 x 15 focus pill at x = 3, radius 4, label at x = 8
static void kinetic_list_draw_row(
    Canvas* canvas,
    size_t row,
    bool focused,
    FuriString* label,
    FuriString* scratch) {
    const int32_t y = KINETIC_LIST_ROW_Y + (int32_t)row * KINETIC_LIST_ROW_PITCH;
    canvas_set_color(canvas, ColorBlack);
    if(focused) {
        canvas_draw_rbox(canvas, 3, y, 58, 15, 4);
        canvas_set_color(canvas, ColorWhite);
    }

    furi_string_set(scratch, label);
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, furi_string_get_cstr(scratch)) > KINETIC_LIST_LABEL_WIDTH) {
        // Body font for wide labels, then an ellipsis if it still does not fit
        canvas_set_font(canvas, FontSecondary);
        elements_string_fit_width(canvas, scratch, KINETIC_LIST_LABEL_WIDTH);
    }
    canvas_draw_str_aligned(
        canvas, KINETIC_LIST_LABEL_X, y + 7, AlignLeft, AlignCenter, furi_string_get_cstr(scratch));
}

static void kinetic_list_draw_callback(Canvas* canvas, void* _model) {
    KineticListModel* model = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header: title at x = 4, rule at y = 15
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, furi_string_get_cstr(model->title));
    canvas_draw_line(canvas, 4, 15, 59, 15);

    if(model->count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 32, 44, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_header));
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 60, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_body));
        canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
        return;
    }

    FuriString* scratch = model->scratch;
    for(size_t row = 0; row < KINETIC_LIST_ROWS; row++) {
        const size_t index = model->scroll + row;
        if(index >= model->count) break;
        kinetic_list_draw_row(canvas, row, index == model->selected, model->items[index], scratch);
    }

    kinetic_list_draw_scrollbar(canvas, model);

    // Footer: position in the left slot, Open and Back icons
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(model->count > KINETIC_LIST_ROWS) {
        char position[8];
        snprintf(
            position,
            sizeof(position),
            "%u/%u",
            (unsigned)((model->selected + 1) % 100),
            (unsigned)(model->count % 100));
        canvas_draw_str(canvas, 4, 126, position);
    }
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

static bool kinetic_list_input_callback(InputEvent* event, void* context) {
    KineticList* list = context;
    bool consumed = false;

    // Keys arrive already remapped for the portrait orientation.
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        if(event->key == InputKeyUp || event->key == InputKeyDown) {
            with_view_model(
                list->view,
                KineticListModel * model,
                {
                    if(model->count > 0) {
                        if(event->key == InputKeyUp) {
                            model->selected = model->selected == 0 ? model->count - 1 :
                                                                     model->selected - 1;
                        } else {
                            model->selected =
                                model->selected + 1 >= model->count ? 0 : model->selected + 1;
                        }
                        kinetic_list_fix_scroll(model);
                    }
                },
                true);
            consumed = true;
        }
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        size_t count = 0;
        size_t selected = 0;
        with_view_model(
            list->view,
            KineticListModel * model,
            {
                count = model->count;
                selected = model->selected;
            },
            false);
        if(count > 0 && list->callback) {
            list->callback(list->context, (uint32_t)selected);
        }
        consumed = true;
    }

    // Back falls through to the scene manager.
    return consumed;
}

KineticList* kinetic_list_alloc(void) {
    KineticList* list = malloc(sizeof(KineticList));
    list->callback = NULL;
    list->context = NULL;
    list->view = view_alloc();
    view_set_orientation(list->view, ViewOrientationVertical);
    view_allocate_model(list->view, ViewModelTypeLocking, sizeof(KineticListModel));
    view_set_context(list->view, list);
    view_set_draw_callback(list->view, kinetic_list_draw_callback);
    view_set_input_callback(list->view, kinetic_list_input_callback);

    with_view_model(
        list->view,
        KineticListModel * model,
        {
            model->title = furi_string_alloc();
            model->empty_header = furi_string_alloc();
            model->empty_body = furi_string_alloc();
            model->scratch = furi_string_alloc();
            for(size_t i = 0; i < KINETIC_LIST_MAX_ITEMS; i++) {
                model->items[i] = NULL;
            }
            model->count = 0;
            model->selected = 0;
            model->scroll = 0;
        },
        false);

    return list;
}

void kinetic_list_free(KineticList* list) {
    furi_check(list);
    kinetic_list_reset(list);
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->empty_header);
            furi_string_free(model->empty_body);
            furi_string_free(model->scratch);
        },
        false);
    view_free(list->view);
    free(list);
}

View* kinetic_list_get_view(KineticList* list) {
    furi_check(list);
    return list->view;
}

void kinetic_list_reset(KineticList* list) {
    furi_check(list);
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            furi_string_reset(model->title);
            furi_string_reset(model->empty_header);
            furi_string_reset(model->empty_body);
            for(size_t i = 0; i < model->count; i++) {
                furi_string_free(model->items[i]);
                model->items[i] = NULL;
            }
            model->count = 0;
            model->selected = 0;
            model->scroll = 0;
        },
        true);
}

void kinetic_list_set_title(KineticList* list, const char* title) {
    furi_check(list);
    with_view_model(
        list->view, KineticListModel * model, { furi_string_set(model->title, title); }, true);
}

void kinetic_list_set_empty_text(KineticList* list, const char* header, const char* body) {
    furi_check(list);
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            furi_string_set(model->empty_header, header);
            furi_string_set(model->empty_body, body);
        },
        true);
}

bool kinetic_list_add_item(KineticList* list, const char* label) {
    furi_check(list);
    bool added = false;
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            if(model->count < KINETIC_LIST_MAX_ITEMS) {
                model->items[model->count++] = furi_string_alloc_set(label);
                added = true;
            }
        },
        true);
    return added;
}

size_t kinetic_list_get_count(KineticList* list) {
    furi_check(list);
    size_t count = 0;
    with_view_model(list->view, KineticListModel * model, { count = model->count; }, false);
    return count;
}

bool kinetic_list_get_item(KineticList* list, size_t index, FuriString* label) {
    furi_check(list);
    furi_check(label);
    bool found = false;
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            if(index < model->count) {
                furi_string_set(label, model->items[index]);
                found = true;
            }
        },
        false);
    return found;
}

void kinetic_list_set_selected(KineticList* list, size_t index) {
    furi_check(list);
    with_view_model(
        list->view,
        KineticListModel * model,
        {
            if(model->count == 0) {
                model->selected = 0;
            } else {
                model->selected = index < model->count ? index : model->count - 1;
            }
            kinetic_list_fix_scroll(model);
        },
        true);
}

size_t kinetic_list_get_selected(KineticList* list) {
    furi_check(list);
    size_t selected = 0;
    with_view_model(list->view, KineticListModel * model, { selected = model->selected; }, false);
    return selected;
}

void kinetic_list_set_callback(KineticList* list, KineticListCallback callback, void* context) {
    furi_check(list);
    list->callback = callback;
    list->context = context;
}
