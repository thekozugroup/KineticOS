#include "hid_mouse_jiggler.h"
#include <gui/elements.h>
#include "../hid.h"

#include "hid_icons.h"
#include "hid_kinetic.h"

#define TAG "HidMouseJiggler"

struct HidMouseJiggler {
    View* view;
    Hid* hid;
    FuriTimer* timer;
};

typedef struct {
    bool connected;
    bool running;
    uint8_t counter;
} HidMouseJigglerModel;

static void hid_mouse_jiggler_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    HidMouseJigglerModel* model = context;

    hid_kinetic_header(canvas, "Jiggler", model->connected);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 32, 26, AlignCenter, AlignTop, "Keeps your");
    canvas_draw_str_aligned(canvas, 32, 36, AlignCenter, AlignTop, "computer");
    canvas_draw_str_aligned(canvas, 32, 46, AlignCenter, AlignTop, "awake");

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 32, 64, AlignCenter, AlignTop, model->running ? "Running" : "Paused");

    // Ok: start or stop, filled while running
    const char* action = model->running ? "Stop" : "Start";
    canvas_set_color(canvas, ColorBlack);
    if(model->running) {
        canvas_draw_rbox(canvas, 2, 86, 60, 15, 4);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, 2, 86, 60, 15, 4);
    }
    canvas_draw_icon(canvas, 17, 89, &I_Ok_btn_9x9);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 30, 94, AlignLeft, AlignCenter, action);
    canvas_set_color(canvas, ColorBlack);

    hid_kinetic_footer(canvas, NULL);
}

static void hid_mouse_jiggler_timer_callback(void* context) {
    furi_assert(context);
    HidMouseJiggler* hid_mouse_jiggler = context;
    with_view_model(
        hid_mouse_jiggler->view,
        HidMouseJigglerModel * model,
        {
            if(model->running) {
                model->counter++;
                hid_hal_mouse_move(
                    hid_mouse_jiggler->hid,
                    (model->counter % 2 == 0) ? MOUSE_MOVE_SHORT : -MOUSE_MOVE_SHORT,
                    0);
            }
        },
        false);
}

static void hid_mouse_jiggler_enter_callback(void* context) {
    furi_assert(context);
    HidMouseJiggler* hid_mouse_jiggler = context;

    furi_timer_start(hid_mouse_jiggler->timer, 500);
}

static void hid_mouse_jiggler_exit_callback(void* context) {
    furi_assert(context);
    HidMouseJiggler* hid_mouse_jiggler = context;
    furi_timer_stop(hid_mouse_jiggler->timer);
}

static bool hid_mouse_jiggler_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    HidMouseJiggler* hid_mouse_jiggler = context;

    bool consumed = false;

    if(event->type == InputTypeShort) {
        with_view_model(
            hid_mouse_jiggler->view,
            HidMouseJigglerModel * model,
            {
                switch(event->key) {
                case InputKeyOk:
                    model->running = !model->running;
                    consumed = true;
                    break;
                case InputKeyBack:
                    model->running = false;
                    break;
                default:
                    consumed = true;
                    break;
                }
            },
            true);
    }

    return consumed;
}

HidMouseJiggler* hid_mouse_jiggler_alloc(Hid* hid) {
    HidMouseJiggler* hid_mouse_jiggler = malloc(sizeof(HidMouseJiggler));

    hid_mouse_jiggler->view = view_alloc();
    view_set_orientation(hid_mouse_jiggler->view, ViewOrientationVertical);
    view_set_context(hid_mouse_jiggler->view, hid_mouse_jiggler);
    view_allocate_model(
        hid_mouse_jiggler->view, ViewModelTypeLocking, sizeof(HidMouseJigglerModel));
    view_set_draw_callback(hid_mouse_jiggler->view, hid_mouse_jiggler_draw_callback);
    view_set_input_callback(hid_mouse_jiggler->view, hid_mouse_jiggler_input_callback);
    view_set_enter_callback(hid_mouse_jiggler->view, hid_mouse_jiggler_enter_callback);
    view_set_exit_callback(hid_mouse_jiggler->view, hid_mouse_jiggler_exit_callback);

    hid_mouse_jiggler->hid = hid;

    hid_mouse_jiggler->timer = furi_timer_alloc(
        hid_mouse_jiggler_timer_callback, FuriTimerTypePeriodic, hid_mouse_jiggler);

    return hid_mouse_jiggler;
}

void hid_mouse_jiggler_free(HidMouseJiggler* hid_mouse_jiggler) {
    furi_assert(hid_mouse_jiggler);

    furi_timer_stop(hid_mouse_jiggler->timer);
    furi_timer_free(hid_mouse_jiggler->timer);

    view_free(hid_mouse_jiggler->view);

    free(hid_mouse_jiggler);
}

View* hid_mouse_jiggler_get_view(HidMouseJiggler* hid_mouse_jiggler) {
    furi_assert(hid_mouse_jiggler);
    return hid_mouse_jiggler->view;
}

void hid_mouse_jiggler_set_connected_status(HidMouseJiggler* hid_mouse_jiggler, bool connected) {
    furi_assert(hid_mouse_jiggler);
    with_view_model(
        hid_mouse_jiggler->view,
        HidMouseJigglerModel * model,
        { model->connected = connected; },
        true);
}
