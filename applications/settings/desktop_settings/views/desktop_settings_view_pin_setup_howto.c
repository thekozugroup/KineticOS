#include <furi.h>
#include <furi_hal.h>
#include <gui/elements.h>
#include <gui/canvas.h>
#include <toolbox/version.h>
#include <assets_icons.h>
#include <gui/modules/kinetic_portrait.h>
#include <dolphin/dolphin.h>

#include "desktop_settings_view_pin_setup_howto.h"

struct DesktopSettingsViewPinSetupHowto {
    View* view;
    DesktopSettingsViewPinSetupHowtoDoneCallback callback;
    void* context;
};

static void desktop_settings_view_pin_setup_howto_draw(Canvas* canvas, void* model) {
    furi_assert(canvas);
    UNUSED(model);

    canvas_clear(canvas);
    kinetic_portrait_header(canvas, "Set a PIN");
    canvas_draw_icon(canvas, 17, 24, &I_Pin_attention_dpad_29x29);
    kinetic_portrait_text(
        canvas,
        FontSecondary,
        KINETIC_PORTRAIT_MARGIN,
        60,
        KINETIC_PORTRAIT_COLUMN,
        100,
        AlignCenter,
        "Your PIN is made of arrow presses");
    kinetic_portrait_buttons(canvas, NULL, NULL, "Next");
}

static bool desktop_settings_view_pin_setup_howto_input(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    DesktopSettingsViewPinSetupHowto* instance = context;
    bool consumed = false;

    if((event->key == InputKeyRight) && (event->type == InputTypeShort)) {
        instance->callback(instance->context);
        consumed = true;
    }

    return consumed;
}

void desktop_settings_view_pin_setup_howto_set_callback(
    DesktopSettingsViewPinSetupHowto* instance,
    DesktopSettingsViewPinSetupHowtoDoneCallback callback,
    void* context) {
    furi_assert(instance);
    furi_assert(callback);
    instance->callback = callback;
    instance->context = context;
}

DesktopSettingsViewPinSetupHowto* desktop_settings_view_pin_setup_howto_alloc(void) {
    DesktopSettingsViewPinSetupHowto* view = malloc(sizeof(DesktopSettingsViewPinSetupHowto));
    view->view = view_alloc();
    view_set_context(view->view, view);
    view_set_orientation(view->view, ViewOrientationVertical);
    view_set_draw_callback(view->view, desktop_settings_view_pin_setup_howto_draw);
    view_set_input_callback(view->view, desktop_settings_view_pin_setup_howto_input);

    return view;
}

void desktop_settings_view_pin_setup_howto_free(DesktopSettingsViewPinSetupHowto* instance) {
    furi_assert(instance);

    view_free(instance->view);
    free(instance);
}

View* desktop_settings_view_pin_setup_howto_get_view(DesktopSettingsViewPinSetupHowto* instance) {
    furi_assert(instance);
    return instance->view;
}
