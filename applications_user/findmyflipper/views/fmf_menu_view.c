#include "fmf_menu_view.h"

#include <furi.h>
#include <findmyflipper_icons.h>

#define FMF_MENU_ROW_HEIGHT (18)
#define FMF_MENU_MAX_ROWS   (5)

struct FmfMenuView {
    View* view;
    FmfViewCallback callback;
    void* context;
};

typedef struct {
    const char* title;
    const char* const* labels;
    size_t count;
    size_t selected;
} FmfMenuViewModel;

static void fmf_menu_view_draw(Canvas* canvas, void* model_ptr) {
    FmfMenuViewModel* model = model_ptr;

    canvas_clear(canvas);
    fmf_ui_title(canvas, model->title ? model->title : "");

    canvas_set_font(canvas, FontPrimary);
    for(size_t i = 0; i < model->count; i++) {
        int32_t y = FMF_UI_CONTENT_TOP + (int32_t)i * (FMF_MENU_ROW_HEIGHT + 1);
        if(i == model->selected) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 0, y, FMF_UI_WIDTH, FMF_MENU_ROW_HEIGHT, 3);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_draw_str_aligned(
            canvas, 8, y + FMF_MENU_ROW_HEIGHT / 2, AlignLeft, AlignCenter, model->labels[i]);
    }

    fmf_ui_footer(canvas, &I_FmfNext_12x12, &I_FmfBack_12x12);
}

static bool fmf_menu_view_input(InputEvent* event, void* context) {
    FmfMenuView* instance = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        bool up = event->key == InputKeyUp;
        with_view_model(
            instance->view,
            FmfMenuViewModel * model,
            {
                if(model->count) {
                    model->selected =
                        (model->selected + (up ? model->count - 1 : 1)) % model->count;
                }
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        size_t selected = 0;
        with_view_model(
            instance->view, FmfMenuViewModel * model, { selected = model->selected; }, false);
        if(instance->callback) instance->callback(instance->context, (uint32_t)selected);
        return true;
    }

    /* Back falls through to the scene manager. */
    return false;
}

FmfMenuView* fmf_menu_view_alloc(void) {
    FmfMenuView* instance = malloc(sizeof(FmfMenuView));

    instance->view = view_alloc();
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(FmfMenuViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, fmf_menu_view_draw);
    view_set_input_callback(instance->view, fmf_menu_view_input);

    return instance;
}

void fmf_menu_view_free(FmfMenuView* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* fmf_menu_view_get_view(FmfMenuView* instance) {
    furi_check(instance);
    return instance->view;
}

void fmf_menu_view_set_items(
    FmfMenuView* instance,
    const char* title,
    const char* const* labels,
    size_t count) {
    furi_check(instance);
    furi_check(count <= FMF_MENU_MAX_ROWS);
    with_view_model(
        instance->view,
        FmfMenuViewModel * model,
        {
            model->title = title;
            model->labels = labels;
            model->count = count;
            if(model->selected >= count) model->selected = 0;
        },
        true);
}

void fmf_menu_view_set_selected(FmfMenuView* instance, size_t index) {
    furi_check(instance);
    with_view_model(
        instance->view,
        FmfMenuViewModel * model,
        { model->selected = index < model->count ? index : 0; },
        true);
}

void fmf_menu_view_set_callback(FmfMenuView* instance, FmfViewCallback callback, void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}
