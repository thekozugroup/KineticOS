#include "power_unplug_usb.h"
#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <gui/modules/kinetic_portrait.h>

struct PowerUnplugUsb {
    View* view;
};

static void power_unplug_usb_draw_callback(Canvas* canvas, void* _model) {
    UNUSED(_model);

    canvas_clear(canvas);
    kinetic_portrait_header(canvas, "USB");
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 32, 46, AlignCenter, AlignTop, "Safe to");
    canvas_draw_str_aligned(canvas, 32, 59, AlignCenter, AlignTop, "unplug");
    kinetic_portrait_text(
        canvas,
        FontSecondary,
        KINETIC_PORTRAIT_MARGIN,
        78,
        KINETIC_PORTRAIT_COLUMN,
        112,
        AlignCenter,
        "You can remove the USB cable now");
}

PowerUnplugUsb* power_unplug_usb_alloc(void) {
    PowerUnplugUsb* power_unplug_usb = malloc(sizeof(PowerUnplugUsb));

    power_unplug_usb->view = view_alloc();
    view_set_context(power_unplug_usb->view, power_unplug_usb);
    view_set_orientation(power_unplug_usb->view, ViewOrientationVertical);
    view_set_draw_callback(power_unplug_usb->view, power_unplug_usb_draw_callback);
    view_set_input_callback(power_unplug_usb->view, NULL);

    return power_unplug_usb;
}

void power_unplug_usb_free(PowerUnplugUsb* power_unplug_usb) {
    furi_assert(power_unplug_usb);
    view_free(power_unplug_usb->view);
    free(power_unplug_usb);
}

View* power_unplug_usb_get_view(PowerUnplugUsb* power_unplug_usb) {
    furi_assert(power_unplug_usb);
    return power_unplug_usb->view;
}
