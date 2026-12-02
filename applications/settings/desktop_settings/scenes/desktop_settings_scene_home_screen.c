#include <furi.h>
#include <gui/scene_manager.h>
#include <desktop/desktop.h>

#include "desktop_settings_scene.h"
#include "../desktop_settings_app.h"

// Edits app->settings in place. Leaving the scene hands them to Desktop, which
// saves them and rebuilds the portrait home screen; the app does the same on exit.

void desktop_settings_scene_home_screen_on_enter(void* context) {
    DesktopSettingsApp* app = context;
    desktop_settings_view_home_screen_set_settings(app->home_screen_view, &app->settings);
    view_dispatcher_switch_to_view(app->view_dispatcher, DesktopSettingsAppViewIdHomeScreen);
}

bool desktop_settings_scene_home_screen_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void desktop_settings_scene_home_screen_on_exit(void* context) {
    DesktopSettingsApp* app = context;
    desktop_settings_sanitize_home(&app->settings);

    Desktop* desktop = furi_record_open(RECORD_DESKTOP);
    desktop_api_set_settings(desktop, &app->settings);
    furi_record_close(RECORD_DESKTOP);
}
