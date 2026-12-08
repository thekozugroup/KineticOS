#pragma once

#include <desktop/desktop_settings.h>
#include "../views/desktop_events.h"
#include <gui/view.h>

typedef struct DesktopViewLocked DesktopViewLocked;

typedef void (*DesktopViewLockedCallback)(DesktopEvent event, void* context);

void desktop_view_locked_set_callback(
    DesktopViewLocked* locked_view,
    DesktopViewLockedCallback callback,
    void* context);
/** Rotate the lock screen to the wide 128x64 layout (true) or portrait (false).
 *  Call before switching the view dispatcher to the lock view.
 */
void desktop_view_locked_set_horizontal(DesktopViewLocked* locked_view, bool horizontal);
/** Set how the lock screen wears itself (same look as the home saver) */
void desktop_view_locked_set_look(
    DesktopViewLocked* locked_view,
    DesktopLockStyle style,
    const char* message);
bool desktop_view_locked_update(DesktopViewLocked* locked_view);
void desktop_view_locked_update_clock(DesktopViewLocked* locked_view);
View* desktop_view_locked_get_view(DesktopViewLocked* locked_view);
DesktopViewLocked* desktop_view_locked_alloc(void);
void desktop_view_locked_free(DesktopViewLocked* locked_view);
void desktop_view_locked_lock(DesktopViewLocked* locked_view, bool pin_locked);
void desktop_view_locked_unlock(DesktopViewLocked* locked_view);
void desktop_view_locked_start_delay(DesktopViewLocked* locked_view);
