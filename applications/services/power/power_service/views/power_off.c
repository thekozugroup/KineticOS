#include "power_off.h"
#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <gui/modules/kinetic_portrait.h>

struct PowerOff {
    View* view;
};

typedef struct {
    PowerOffResponse response;
    uint32_t time_left_sec;
} PowerOffModel;

static void power_off_draw_callback(Canvas* canvas, void* _model) {
    furi_assert(_model);
    PowerOffModel* model = _model;
    char buff[32];

    canvas_clear(canvas);
    kinetic_portrait_header(canvas, "Battery low");
    canvas_draw_icon(canvas, 6, 22, &I_BatteryBody_52x28);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 32, 56, AlignCenter, AlignTop, "Charge me");

    canvas_set_font(canvas, FontSecondary);
    if(model->response == PowerOffResponseDefault) {
        snprintf(buff, sizeof(buff), "Off in %lus", model->time_left_sec);
        canvas_draw_str_aligned(canvas, 32, 69, AlignCenter, AlignTop, buff);
        kinetic_portrait_buttons(canvas, "Cancel", "Off now", "Hide");
    } else {
        canvas_draw_str_aligned(canvas, 32, 69, AlignCenter, AlignTop, "Don't forget!");
        canvas_draw_str_aligned(canvas, 32, 100, AlignCenter, AlignTop, "Hold a second...");
    }
}

static bool power_off_input_callback(InputEvent* event, void* context) {
    PowerOff* power_off = context;

    bool consumed = false;
    PowerOffModel* model = view_get_model(power_off->view);
    if(model->response == PowerOffResponseDefault && event->type == InputTypeShort) {
        if(event->key == InputKeyOk) {
            model->response = PowerOffResponseOk;
            consumed = true;
        } else if(event->key == InputKeyLeft) {
            model->response = PowerOffResponseCancel;
            consumed = true;
        } else if(event->key == InputKeyRight) {
            model->response = PowerOffResponseHide;
            consumed = true;
        }
    }
    view_commit_model(power_off->view, consumed);

    return true;
}

PowerOff* power_off_alloc(void) {
    PowerOff* power_off = malloc(sizeof(PowerOff));

    power_off->view = view_alloc();
    view_allocate_model(power_off->view, ViewModelTypeLocking, sizeof(PowerOffModel));
    view_set_context(power_off->view, power_off);
    view_set_orientation(power_off->view, ViewOrientationVertical);
    view_set_draw_callback(power_off->view, power_off_draw_callback);
    view_set_input_callback(power_off->view, power_off_input_callback);

    return power_off;
}

void power_off_free(PowerOff* power_off) {
    furi_assert(power_off);
    view_free(power_off->view);
    free(power_off);
}

View* power_off_get_view(PowerOff* power_off) {
    furi_assert(power_off);
    return power_off->view;
}

void power_off_set_time_left(PowerOff* power_off, uint8_t time_left) {
    furi_assert(power_off);
    with_view_model(
        power_off->view, PowerOffModel * model, { model->time_left_sec = time_left; }, true);
}

PowerOffResponse power_off_get_response(PowerOff* power_off) {
    furi_assert(power_off);
    PowerOffResponse response;
    with_view_model(
        power_off->view, PowerOffModel * model, { response = model->response; }, false);
    return response;
}
