#pragma once

#include <gui/view.h>

#include <desktop/desktop_settings.h>

typedef struct DesktopSettingsViewLockScreen DesktopSettingsViewLockScreen;

typedef void (*DesktopSettingsViewLockScreenMessageCallback)(void* context);

DesktopSettingsViewLockScreen* desktop_settings_view_lock_screen_alloc(void);
void desktop_settings_view_lock_screen_free(DesktopSettingsViewLockScreen* instance);
View* desktop_settings_view_lock_screen_get_view(DesktopSettingsViewLockScreen* instance);

/** Show a live preview of the lock screen and edit its style and message.
 *  Edits app->settings in place; the scene hands them back to Desktop on exit.
 */
void desktop_settings_view_lock_screen_set_settings(
    DesktopSettingsViewLockScreen* instance,
    DesktopSettings* settings,
    DesktopSettingsViewLockScreenMessageCallback message_callback,
    void* message_context);
