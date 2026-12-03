#include <furi.h>
#include <furi_hal.h>
#include <assets_icons.h>
#include <loader/loader.h>
#include <notification/notification_messages.h>

#include "../desktop_i.h"
#include "../views/desktop_events.h"
#include "../views/desktop_view_main.h"
#include "desktop_scene.h"

#define TAG "DesktopSrv"

static void desktop_scene_main_open_home_item(Desktop* desktop, uint32_t id) {
    const DesktopHomeItemInfo* info = desktop_settings_home_item(id);
    if(info && info->app) {
        loader_start_detached_with_gui_error(desktop->loader, info->app, info->args);
    }
}

void desktop_scene_main_callback(DesktopEvent event, void* context) {
    Desktop* desktop = (Desktop*)context;
    if(desktop->in_transition) return;
    view_dispatcher_send_custom_event(desktop->view_dispatcher, event);
}

void desktop_scene_main_on_enter(void* context) {
    Desktop* desktop = (Desktop*)context;
    DesktopMainView* main_view = desktop->main_view;

    desktop_main_set_callback(main_view, desktop_scene_main_callback, desktop);

    view_dispatcher_switch_to_view(
        desktop->view_dispatcher,
        scene_manager_get_scene_state(desktop->scene_manager, DesktopSceneMain));
}

bool desktop_scene_main_on_event(void* context, SceneManagerEvent event) {
    Desktop* desktop = (Desktop*)context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        desktop_main_update_clock(desktop->main_view);
    } else if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case DesktopMainEventReadNfc:
            loader_start_detached_with_gui_error(desktop->loader, "NFC", "kinetic-read");
            consumed = true;
            break;
        case DesktopMainEventReadRfid:
            loader_start_detached_with_gui_error(desktop->loader, "125 kHz RFID", "kinetic-read");
            consumed = true;
            break;
        case DesktopMainEventOpenRemotes:
            loader_start_detached_with_gui_error(desktop->loader, "Infrared", "kinetic-remotes");
            consumed = true;
            break;
        case DesktopMainEventOpenSecurityKey:
            loader_start_detached_with_gui_error(desktop->loader, "U2F", "kinetic-key");
            consumed = true;
            break;
        case DesktopMainEventOpenStockNfc:
            loader_start_detached_with_gui_error(desktop->loader, "NFC", NULL);
            consumed = true;
            break;

        case DesktopMainEventOpenStockRfid:
            loader_start_detached_with_gui_error(desktop->loader, "125 kHz RFID", NULL);
            consumed = true;
            break;

        case DesktopMainEventOpenStockInfrared:
            loader_start_detached_with_gui_error(desktop->loader, "Infrared", NULL);
            consumed = true;
            break;

        case DesktopMainEventOpenStockSubGhz:
            loader_start_detached_with_gui_error(desktop->loader, "Sub-GHz", NULL);
            consumed = true;
            break;

        case DesktopMainEventOpenStockIbutton:
            loader_start_detached_with_gui_error(desktop->loader, "iButton", NULL);
            consumed = true;
            break;

        case DesktopMainEventOpenStockGpio:
            loader_start_detached_with_gui_error(desktop->loader, "GPIO", NULL);
            consumed = true;
            break;

        case DesktopMainEventLaunchStagedApp: {
            // A row was taken on the flat Apps page inside the launcher view.
            char target[64];
            if(desktop_main_take_staged_app(desktop->main_view, target, sizeof(target))) {
                loader_start_detached_with_gui_error(desktop->loader, target, NULL);
            }
            consumed = true;
            break;
        }

        case DesktopMainEventOpenMenu:
            loader_show_menu(desktop->loader);
            consumed = true;
            break;

        case DesktopMainEventOpenLauncher:
            scene_manager_set_scene_state(
                desktop->scene_manager, DesktopSceneMain, DesktopViewIdLauncher);
            view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdLauncher);
            consumed = true;
            break;

        case DesktopMainEventOpenAdvancedPage:
            consumed = true;
            break;

        case DesktopMainEventRotateLauncher:
            desktop_main_set_horizontal(
                desktop->main_view, !desktop_main_is_horizontal(desktop->main_view));
            notification_message(desktop->notification, &sequence_single_vibro);
            consumed = true;
            break;

        case DesktopMainEventReloadLauncherView:
            view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdLauncher);
            consumed = true;
            break;

        case DesktopMainEventLock:
            desktop_lock(desktop);
            consumed = true;
            break;

        case DesktopMainEventOpenLockMenu:
            scene_manager_next_scene(desktop->scene_manager, DesktopSceneLockMenu);
            consumed = true;
            break;

        case DesktopMainEventOpenPowerOff: {
            loader_start_detached_with_gui_error(desktop->loader, "Power", "off");
            consumed = true;
            break;
        }

        default:
            if(event.event >= (uint32_t)DesktopMainEventOpenHomeItem &&
               event.event < (uint32_t)DesktopMainEventOpenHomeItem + DESKTOP_HOME_ITEM_COUNT) {
                desktop_scene_main_open_home_item(
                    desktop, event.event - (uint32_t)DesktopMainEventOpenHomeItem);
                consumed = true;
            }
            break;
        }
    }

    return consumed;
}

void desktop_scene_main_on_exit(void* context) {
    UNUSED(context);
}
