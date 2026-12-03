#include "lfrfid_view_kinetic_list.h"
#include <gui/elements.h>
#include <assets_icons.h>
#include <furi.h>

#define KLIST_MARGIN      4
#define KLIST_COLUMN      56
#define KLIST_ROW_X       3
#define KLIST_ROW_Y       22
#define KLIST_ROW_W       58
#define KLIST_ROW_H       15
#define KLIST_ROW_PITCH   16
#define KLIST_ROW_RADIUS  4
#define KLIST_LABEL_X     6
#define KLIST_LABEL_W     51
#define KLIST_VISIBLE     5
#define KLIST_SCROLL_X    62
#define KLIST_SCROLL_W    2
#define KLIST_FOOTER_Y    116
#define KLIST_FOOTER_MID  26
#define KLIST_FOOTER_BACK 49

struct LfRfidKineticList {
    View* view;
    LfRfidKineticListCallback callback;
    void* context;
};

typedef struct {
    FuriString* header;
    FuriString* empty_title;
    FuriString* empty_hint;
    FuriString* scratch; // Draw-time buffer, allocated once so drawing never mallocs
    FuriString* items[LFRFID_KINETIC_LIST_MAX_ITEMS];
    size_t count;
    size_t selected;
    size_t offset;
} LfRfidKineticListModel;

static void lfrfid_kinetic_list_update_offset(LfRfidKineticListModel* model) {
    if(model->count <= KLIST_VISIBLE) {
        model->offset = 0;
        return;
    }
    if(model->selected < model->offset) {
        model->offset = model->selected;
    } else if(model->selected >= model->offset + KLIST_VISIBLE) {
        model->offset = model->selected - KLIST_VISIBLE + 1;
    }
    if(model->offset > model->count - KLIST_VISIBLE) {
        model->offset = model->count - KLIST_VISIBLE;
    }
}

static void lfrfid_kinetic_list_draw_callback(Canvas* canvas, void* _model) {
    LfRfidKineticListModel* model = _model;
    FuriString* tmp = model->scratch;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header + 1px rule
    canvas_set_font(canvas, FontPrimary);
    furi_string_set(tmp, model->header);
    elements_string_fit_width(canvas, tmp, KLIST_COLUMN);
    canvas_draw_str_aligned(
        canvas, KLIST_MARGIN, 4, AlignLeft, AlignTop, furi_string_get_cstr(tmp));
    canvas_draw_line(canvas, KLIST_MARGIN, 15, KLIST_MARGIN + KLIST_COLUMN - 1, 15);

    const int32_t center = canvas_width(canvas) / 2;

    if(model->count == 0) {
        canvas_set_font(canvas, FontPrimary);
        elements_multiline_text_aligned(
            canvas, center, 40, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_title));
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, center, 68, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_hint));
    } else {
        const size_t visible = model->count < KLIST_VISIBLE ? model->count : KLIST_VISIBLE;
        for(size_t i = 0; i < visible; i++) {
            const size_t index = model->offset + i;
            const int32_t y = KLIST_ROW_Y + (int32_t)i * KLIST_ROW_PITCH;
            const bool focused = index == model->selected;

            if(focused) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_rbox(
                    canvas, KLIST_ROW_X, y, KLIST_ROW_W, KLIST_ROW_H, KLIST_ROW_RADIUS);
                canvas_set_color(canvas, ColorWhite);
            }

            furi_string_set(tmp, model->items[index]);
            canvas_set_font(canvas, FontPrimary);
            if(canvas_string_width(canvas, furi_string_get_cstr(tmp)) > KLIST_LABEL_W) {
                canvas_set_font(canvas, FontSecondary);
                elements_string_fit_width(canvas, tmp, KLIST_LABEL_W);
            }
            canvas_draw_str(canvas, KLIST_LABEL_X, y + 11, furi_string_get_cstr(tmp));
            canvas_set_color(canvas, ColorBlack);
        }

        if(model->count > KLIST_VISIBLE) {
            // 2px scrollbar thumb beside the rows
            const int32_t track_h = KLIST_VISIBLE * KLIST_ROW_PITCH - 1;
            int32_t thumb_h = (track_h * KLIST_VISIBLE) / (int32_t)model->count;
            if(thumb_h < 4) thumb_h = 4;
            const int32_t thumb_y = KLIST_ROW_Y + ((track_h - thumb_h) * (int32_t)model->offset) /
                                                      (int32_t)(model->count - KLIST_VISIBLE);
            canvas_draw_box(canvas, KLIST_SCROLL_X, thumb_y, KLIST_SCROLL_W, thumb_h);

            // Position counter in the left footer slot
            canvas_set_font(canvas, FontSecondary);
            furi_string_printf(
                tmp, "%u/%u", (unsigned)(model->selected + 1), (unsigned)model->count);
            canvas_draw_str_aligned(
                canvas,
                KLIST_MARGIN,
                KLIST_FOOTER_Y + 6,
                AlignLeft,
                AlignCenter,
                furi_string_get_cstr(tmp));
        }

        canvas_draw_icon(canvas, KLIST_FOOTER_MID, KLIST_FOOTER_Y, &I_KineticActionNext_12x12);
    }

    canvas_draw_icon(canvas, KLIST_FOOTER_BACK, KLIST_FOOTER_Y, &I_KineticActionBack_12x12);
}

static bool lfrfid_kinetic_list_input_callback(InputEvent* event, void* context) {
    LfRfidKineticList* list = context;
    bool consumed = false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            const bool up = event->key == InputKeyUp;
            with_view_model(
                list->view,
                LfRfidKineticListModel * model,
                {
                    if(model->count > 0) {
                        if(up) {
                            model->selected = model->selected == 0 ? model->count - 1 :
                                                                     model->selected - 1;
                        } else {
                            model->selected =
                                model->selected + 1 >= model->count ? 0 : model->selected + 1;
                        }
                        lfrfid_kinetic_list_update_offset(model);
                    }
                },
                true);
        }
        consumed = true;
    } else if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) {
            size_t count = 0;
            size_t selected = 0;
            with_view_model(
                list->view,
                LfRfidKineticListModel * model,
                {
                    count = model->count;
                    selected = model->selected;
                },
                false);
            if(count > 0 && list->callback) {
                list->callback(list->context, (uint32_t)selected);
            }
        }
        consumed = true;
    }

    return consumed;
}

LfRfidKineticList* lfrfid_kinetic_list_alloc(void) {
    LfRfidKineticList* list = malloc(sizeof(LfRfidKineticList));
    list->view = view_alloc();
    list->callback = NULL;
    list->context = NULL;
    view_set_context(list->view, list);
    view_allocate_model(list->view, ViewModelTypeLocking, sizeof(LfRfidKineticListModel));

    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            model->header = furi_string_alloc();
            model->empty_title = furi_string_alloc();
            model->empty_hint = furi_string_alloc();
            model->scratch = furi_string_alloc();
            for(size_t i = 0; i < LFRFID_KINETIC_LIST_MAX_ITEMS; i++) {
                model->items[i] = NULL;
            }
            model->count = 0;
            model->selected = 0;
            model->offset = 0;
        },
        false);

    view_set_draw_callback(list->view, lfrfid_kinetic_list_draw_callback);
    view_set_input_callback(list->view, lfrfid_kinetic_list_input_callback);
    view_set_orientation(list->view, ViewOrientationVertical);

    return list;
}

static void lfrfid_kinetic_list_clear_items(LfRfidKineticListModel* model) {
    for(size_t i = 0; i < model->count; i++) {
        furi_string_free(model->items[i]);
        model->items[i] = NULL;
    }
    model->count = 0;
    model->selected = 0;
    model->offset = 0;
}

void lfrfid_kinetic_list_free(LfRfidKineticList* list) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            lfrfid_kinetic_list_clear_items(model);
            furi_string_free(model->header);
            furi_string_free(model->empty_title);
            furi_string_free(model->empty_hint);
            furi_string_free(model->scratch);
        },
        false);
    view_free(list->view);
    free(list);
}

View* lfrfid_kinetic_list_get_view(LfRfidKineticList* list) {
    furi_check(list);
    return list->view;
}

void lfrfid_kinetic_list_reset(LfRfidKineticList* list) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            lfrfid_kinetic_list_clear_items(model);
            furi_string_reset(model->header);
            furi_string_reset(model->empty_title);
            furi_string_reset(model->empty_hint);
        },
        false);
    list->callback = NULL;
    list->context = NULL;
}

void lfrfid_kinetic_list_set_header(LfRfidKineticList* list, const char* header) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        { furi_string_set(model->header, header); },
        true);
}

void lfrfid_kinetic_list_set_empty_text(
    LfRfidKineticList* list,
    const char* title,
    const char* hint) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            furi_string_set(model->empty_title, title);
            furi_string_set(model->empty_hint, hint);
        },
        true);
}

bool lfrfid_kinetic_list_add_item(LfRfidKineticList* list, const char* label) {
    furi_check(list);
    bool added = false;
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            if(model->count < LFRFID_KINETIC_LIST_MAX_ITEMS) {
                model->items[model->count++] = furi_string_alloc_set(label);
                added = true;
            }
        },
        true);
    return added;
}

void lfrfid_kinetic_list_sort(LfRfidKineticList* list) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            for(size_t i = 1; i < model->count; i++) {
                FuriString* key = model->items[i];
                size_t j = i;
                while(j > 0 && strcasecmp(
                                   furi_string_get_cstr(model->items[j - 1]),
                                   furi_string_get_cstr(key)) > 0) {
                    model->items[j] = model->items[j - 1];
                    j--;
                }
                model->items[j] = key;
            }
        },
        true);
}

size_t lfrfid_kinetic_list_get_count(LfRfidKineticList* list) {
    furi_check(list);
    size_t count = 0;
    with_view_model(list->view, LfRfidKineticListModel * model, { count = model->count; }, false);
    return count;
}

bool lfrfid_kinetic_list_get_item(LfRfidKineticList* list, size_t index, FuriString* out) {
    furi_check(list);
    furi_check(out);
    bool found = false;
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            if(index < model->count) {
                furi_string_set(out, model->items[index]);
                found = true;
            }
        },
        false);
    return found;
}

void lfrfid_kinetic_list_set_selected(LfRfidKineticList* list, size_t index) {
    furi_check(list);
    with_view_model(
        list->view,
        LfRfidKineticListModel * model,
        {
            model->selected = (model->count == 0)    ? 0 :
                              (index < model->count) ? index :
                                                       model->count - 1;
            lfrfid_kinetic_list_update_offset(model);
        },
        true);
}

size_t lfrfid_kinetic_list_get_selected(LfRfidKineticList* list) {
    furi_check(list);
    size_t selected = 0;
    with_view_model(
        list->view, LfRfidKineticListModel * model, { selected = model->selected; }, false);
    return selected;
}

void lfrfid_kinetic_list_set_callback(
    LfRfidKineticList* list,
    LfRfidKineticListCallback callback,
    void* context) {
    furi_check(list);
    list->callback = callback;
    list->context = context;
}
