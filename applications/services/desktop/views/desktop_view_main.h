#pragma once

#include <gui/view.h>
#include "desktop_events.h"

typedef struct DesktopMainView DesktopMainView;

typedef void (*DesktopMainViewCallback)(DesktopEvent event, void* context);

void desktop_main_set_callback(
    DesktopMainView* main_view,
    DesktopMainViewCallback callback,
    void* context);

View* desktop_main_get_view(DesktopMainView* main_view);
View* desktop_main_get_launcher_view(DesktopMainView* main_view);
void desktop_main_reset_launcher(DesktopMainView* main_view);
bool desktop_main_clock_tick(uint16_t* clock_stamp);
void desktop_main_draw_saver(Canvas* canvas, const char* hint);
void desktop_main_update_clock(DesktopMainView* main_view);
void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode);
void desktop_main_set_lock_screen_state(DesktopMainView* main_view, bool enabled);
void desktop_main_set_home_config(
    DesktopMainView* main_view,
    const uint8_t* home_order,
    uint32_t home_visible_mask);
DesktopMainView* desktop_main_alloc(void);
void desktop_main_free(DesktopMainView* main_view);
