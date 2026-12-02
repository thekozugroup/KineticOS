#pragma once

#include <gui/view.h>
#include <desktop/desktop_settings.h>

typedef struct DesktopSettingsViewHomeScreen DesktopSettingsViewHomeScreen;

DesktopSettingsViewHomeScreen* desktop_settings_view_home_screen_alloc(void);
void desktop_settings_view_home_screen_free(DesktopSettingsViewHomeScreen* instance);
View* desktop_settings_view_home_screen_get_view(DesktopSettingsViewHomeScreen* instance);

/** Edit settings->home_order and settings->home_visible_mask in place.
 * The settings must outlive the view while it is shown.
 */
void desktop_settings_view_home_screen_set_settings(
    DesktopSettingsViewHomeScreen* instance,
    DesktopSettings* settings);
