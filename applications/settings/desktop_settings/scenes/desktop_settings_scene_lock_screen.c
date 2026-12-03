#include <furi.h>
#include <gui/scene_manager.h>
#include <gui/modules/text_input.h>
#include <desktop/desktop.h>

#include "../desktop_settings_app.h"
#include "desktop_settings_scene.h"

// Edits app->settings in place. Leaving the scene hands them to Desktop, which
// saves them and repaints the lock screen and saver; the app does the same on exit.

#define LOCK_MESSAGE_BACK_EVENT (1)

static void desktop_settings_scene_lock_message_open(void* context) {
    DesktopSettingsApp* app = context;
    scene_manager_next_scene(app->scene_manager, DesktopSettingsAppSceneLockMessage);
}

static void desktop_settings_scene_lock_message_done(void* context) {
    DesktopSettingsApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, LOCK_MESSAGE_BACK_EVENT);
}

void desktop_settings_scene_lock_screen_on_enter(void* context) {
    DesktopSettingsApp* app = context;
    desktop_settings_view_lock_screen_set_settings(
        app->lock_screen_view,
        &app->settings,
        desktop_settings_scene_lock_message_open,
        app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DesktopSettingsAppViewIdLockScreen);
}

bool desktop_settings_scene_lock_screen_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void desktop_settings_scene_lock_screen_on_exit(void* context) {
    DesktopSettingsApp* app = context;
    desktop_settings_view_lock_screen_set_settings(app->lock_screen_view, NULL, NULL, NULL);
    Desktop* desktop = furi_record_open(RECORD_DESKTOP);
    desktop_api_set_settings(desktop, &app->settings);
    furi_record_close(RECORD_DESKTOP);
}

void desktop_settings_scene_lock_message_on_enter(void* context) {
    DesktopSettingsApp* app = context;
    text_input_reset(app->text_input_view);
    text_input_set_header_text(app->text_input_view, "Lock message");
    text_input_set_result_callback(
        app->text_input_view,
        desktop_settings_scene_lock_message_done,
        app,
        app->settings.lock_message,
        DESKTOP_LOCK_MESSAGE_MAX,
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, DesktopSettingsAppViewIdTextInput);
}

bool desktop_settings_scene_lock_message_on_event(void* context, SceneManagerEvent event) {
    DesktopSettingsApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == LOCK_MESSAGE_BACK_EVENT) {
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, DesktopSettingsAppSceneLockScreen);
        consumed = true;
    }

    return consumed;
}

void desktop_settings_scene_lock_message_on_exit(void* context) {
    UNUSED(context);
}
