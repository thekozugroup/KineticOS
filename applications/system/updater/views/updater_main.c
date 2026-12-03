#include <gui/gui_i.h>
#include <gui/view.h>
#include <gui/elements.h>
#include <gui/canvas.h>
#include <assets_icons.h>
#include <furi.h>
#include <input/input.h>

#include "../updater_i.h"
#include "updater_main.h"

struct UpdaterMainView {
    View* view;
    ViewDispatcher* view_dispatcher;
    FuriPubSubSubscription* subscription;
    void* context;
};

static const uint8_t PROGRESS_RENDER_STEP = 1; /* percent, to limit rendering rate */

typedef struct {
    FuriString* status;
    uint8_t progress, rendered_progress;
    bool failed;
} UpdaterProgressModel;

void updater_main_model_set_state(
    UpdaterMainView* main_view,
    const char* message,
    uint8_t progress,
    bool failed) {
    bool update = false;
    with_view_model(
        main_view->view,
        UpdaterProgressModel * model,
        {
            model->failed = failed;
            model->progress = progress;
            if(furi_string_cmp_str(model->status, message)) {
                furi_string_set(model->status, message);
                model->rendered_progress = progress;
                update = true;
            } else if(
                (model->rendered_progress > progress) ||
                ((progress - model->rendered_progress) > PROGRESS_RENDER_STEP)) {
                model->rendered_progress = progress;
                update = true;
            }
        },
        update);
}

View* updater_main_get_view(UpdaterMainView* main_view) {
    furi_assert(main_view);
    return main_view->view;
}

bool updater_main_input(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    UpdaterMainView* main_view = context;
    if(!main_view->view_dispatcher) {
        return true;
    }

    if((event->type == InputTypeShort) && (event->key == InputKeyOk)) {
        view_dispatcher_send_custom_event(
            main_view->view_dispatcher, UpdaterCustomEventRetryUpdate);
    } else if((event->type == InputTypeLong) && (event->key == InputKeyBack)) {
        view_dispatcher_send_custom_event(
            main_view->view_dispatcher, UpdaterCustomEventCancelUpdate);
    }

    return true;
}

static void updater_main_draw_header(Canvas* canvas, const char* title) {
    // Heading: left-aligned title and rule
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, title);
    canvas_draw_line(canvas, 4, 15, 59, 15);
}

static void updater_main_draw_callback(Canvas* canvas, void* _model) {
    UpdaterProgressModel* model = _model;
    char percent[8];

    canvas_clear(canvas);

    if(model->failed) {
        updater_main_draw_header(canvas, "Failed");
        canvas_draw_icon(canvas, 17, 21, &I_Warning_30x23);
        elements_text_box(
            canvas,
            4,
            48,
            56,
            40,
            AlignCenter,
            AlignTop,
            furi_string_get_cstr(model->status),
            false);

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_icon(canvas, 4, 92, &I_Ok_btn_9x9);
        canvas_draw_str_aligned(canvas, 16, 93, AlignLeft, AlignTop, "Retry");
        canvas_draw_icon(canvas, 3, 104, &I_Pin_back_arrow_10x8);
        canvas_draw_str_aligned(canvas, 16, 104, AlignLeft, AlignTop, "Hold: quit");
        canvas_draw_icon(canvas, 26, 116, &I_KineticActionRetry_12x12);
        canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
    } else {
        updater_main_draw_header(canvas, "Updating");
        canvas_set_font(canvas, FontBigNumbers);
        snprintf(percent, sizeof(percent), "%u", model->progress);
        const int32_t width = canvas_string_width(canvas, percent) + 2 + 10;
        const int32_t x = 32 - width / 2;
        canvas_draw_str_aligned(canvas, x, 44, AlignLeft, AlignBottom, percent);
        canvas_draw_icon(canvas, x + width - 10, 30, &I_Percent_10x14);

        elements_progress_bar(canvas, 4, 52, 56, (float)model->progress / 100);
        elements_text_box(
            canvas,
            4,
            70,
            56,
            40,
            AlignCenter,
            AlignTop,
            furi_string_get_cstr(model->status),
            false);
    }
}

UpdaterMainView* updater_main_alloc(void) {
    UpdaterMainView* main_view = malloc(sizeof(UpdaterMainView));

    main_view->view = view_alloc();
    view_allocate_model(main_view->view, ViewModelTypeLocking, sizeof(UpdaterProgressModel));

    with_view_model(
        main_view->view,
        UpdaterProgressModel * model,
        { model->status = furi_string_alloc_set("Waiting for SD card"); },
        true);

    view_set_context(main_view->view, main_view);
    view_set_orientation(main_view->view, ViewOrientationVertical);
    view_set_input_callback(main_view->view, updater_main_input);
    view_set_draw_callback(main_view->view, updater_main_draw_callback);

    return main_view;
}

void updater_main_free(UpdaterMainView* main_view) {
    furi_assert(main_view);
    with_view_model(
        main_view->view, UpdaterProgressModel * model, { furi_string_free(model->status); }, false);
    view_free(main_view->view);
    free(main_view);
}

void updater_main_set_storage_pubsub(UpdaterMainView* main_view, FuriPubSubSubscription* sub) {
    main_view->subscription = sub;
}

FuriPubSubSubscription* updater_main_get_storage_pubsub(UpdaterMainView* main_view) {
    return main_view->subscription;
}

void updater_main_set_view_dispatcher(UpdaterMainView* main_view, ViewDispatcher* view_dispatcher) {
    main_view->view_dispatcher = view_dispatcher;
}
