#include "../findmyflipper.h"
#include <findmyflipper_icons.h>

void findmyflipper_scene_about_on_enter(void* context) {
    FindMyFlipper* app = context;
    Widget* widget = app->widget;

    widget_reset(widget);
    widget_add_text_scroll_element(
        widget,
        0,
        0,
        64,
        112,
        "\e#About\n"
        "Find My\n"
        "Device 0.1\n"
        "\n"
        "UI preview.\n"
        "The radio is\n"
        "not wired up:\n"
        "no beacon is\n"
        "sent and no\n"
        "scan runs.\n"
        "\n"
        "This is not\n"
        "an Apple\n"
        "Find My or\n"
        "Google Find\n"
        "Hub product.\n"
        "\n"
        "Plan: see\n"
        "FindMyFlipper\n"
        ".md in the\n"
        "KineticOS\n"
        "docs.");
    widget_add_icon_element(widget, 49, 116, &I_FmfBack_12x12);

    view_dispatcher_switch_to_view(app->view_dispatcher, FindMyFlipperViewWidget);
}

bool findmyflipper_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void findmyflipper_scene_about_on_exit(void* context) {
    FindMyFlipper* app = context;
    widget_reset(app->widget);
}
