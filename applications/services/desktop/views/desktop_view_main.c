#include <furi.h>
#include <furi_hal_rtc.h>
#include <assets_icons.h>
#include <locale/locale.h>

#include "desktop_view_main.h"

struct DesktopMainView {
    View* view;
    View* launcher_view;
    DesktopMainViewCallback callback;
    void* context;
    FuriTimer* poweroff_timer;
    bool dummy_mode;
    bool lock_screen_enabled;
};

#define DESKTOP_MAIN_VIEW_POWEROFF_TIMEOUT 5000

typedef enum {
    DesktopLauncherPageHome,
    DesktopLauncherPageSaver,
    DesktopLauncherPageAdvanced,
} DesktopLauncherPage;

typedef struct {
    size_t selected;
    size_t advanced_selected;
    DesktopLauncherPage page;
    uint16_t clock_stamp;
} DesktopLauncherModel;

typedef struct {
    const char* label;
    DesktopEvent event;
} DesktopLauncherItem;

static const DesktopLauncherItem launcher_items[] = {
    {"Read NFC", DesktopMainEventReadNfc},
    {"Read RFID", DesktopMainEventReadRfid},
    {"Remotes", DesktopMainEventOpenRemotes},
    {"2FA Key", DesktopMainEventOpenSecurityKey},
    {"Advanced", DesktopMainEventOpenLegacyDesktop},
};

static const DesktopLauncherItem advanced_items[] = {
    {"NFC", DesktopMainEventOpenStockNfc},
    {"125 kHz RFID", DesktopMainEventOpenStockRfid},
    {"Infrared", DesktopMainEventOpenStockInfrared},
    {"Sub-GHz", DesktopMainEventOpenStockSubGhz},
    {"iButton", DesktopMainEventOpenStockIbutton},
    {"GPIO", DesktopMainEventOpenStockGpio},
    {"Apps", DesktopMainEventOpenStockApps},
    {"Settings", DesktopMainEventOpenMenu},
};

static void desktop_main_poweroff_timer_callback(void* context) {
    DesktopMainView* main_view = context;
    main_view->callback(DesktopMainEventOpenPowerOff, main_view->context);
}

static void desktop_main_poweroff_input(DesktopMainView* main_view, const InputEvent* event) {
    if(event->key == InputKeyBack) {
        if(event->type == InputTypePress) {
            furi_timer_start(main_view->poweroff_timer, DESKTOP_MAIN_VIEW_POWEROFF_TIMEOUT);
        } else if(event->type == InputTypeRelease) {
            furi_timer_stop(main_view->poweroff_timer);
        }
    }
}

static void desktop_main_exit(void* context) {
    DesktopMainView* main_view = context;
    furi_timer_stop(main_view->poweroff_timer);
}

static void desktop_main_draw_heading(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Kinetic");
    canvas_draw_line(canvas, 4, 15, 59, 15);
}

bool desktop_main_clock_tick(uint16_t* clock_stamp) {
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);
    const uint16_t stamp = datetime.hour * 60 + datetime.minute;
    const bool changed = *clock_stamp != stamp;
    *clock_stamp = stamp;
    return changed;
}

void desktop_main_draw_saver(Canvas* canvas, const char* hint) {
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);

    char time[8];
    if(locale_get_time_format() == LocaleTimeFormat12h) {
        uint8_t hour = datetime.hour % 12;
        snprintf(time, sizeof(time), "%u:%02u", hour ? hour : 12, datetime.minute);
    } else {
        snprintf(time, sizeof(time), "%02u:%02u", datetime.hour, datetime.minute);
    }

    // Time lockup centered; small Kinetic label sits under it, left aligned
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 32, 48, AlignCenter, AlignTop, time);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 78, AlignLeft, AlignTop, "Kinetic");

    if(hint) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 32, 119, AlignCenter, AlignBottom, hint);
    }
}

static void desktop_main_advanced_draw(Canvas* canvas, size_t selected) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Advanced");
    canvas_draw_line(canvas, 4, 15, 59, 15);

    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < COUNT_OF(advanced_items); i++) {
        const int32_t y = 19 + (int32_t)i * 11;
        const bool full_menu = advanced_items[i].event == DesktopMainEventOpenMenu;
        canvas_set_color(canvas, ColorBlack);
        if(i == selected) {
            canvas_draw_rbox(canvas, 2, y, 60, full_menu ? 19 : 11, 3);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 5, y + 8, advanced_items[i].label);
        if(full_menu) {
            canvas_draw_str(canvas, 5, y + 18, "via Full Menu");
        }
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

static void desktop_main_launcher_draw(Canvas* canvas, void* context) {
    const DesktopLauncherModel* model = context;
    if(model->page == DesktopLauncherPageAdvanced) {
        desktop_main_advanced_draw(canvas, model->advanced_selected);
        return;
    }

    if(model->page == DesktopLauncherPageSaver) {
        desktop_main_draw_saver(canvas, NULL);
        return;
    }

    desktop_main_draw_heading(canvas);
    canvas_set_font(canvas, FontPrimary);
    for(size_t i = 0; i < COUNT_OF(launcher_items); i++) {
        const int32_t y = 26 + (int32_t)i * 16;
        canvas_set_color(canvas, ColorBlack);
        if(i == model->selected) {
            canvas_draw_rbox(canvas, 3, y, 58, 15, 4);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, 8, y + 7, AlignLeft, AlignCenter, launcher_items[i].label);
    }

    const bool advanced = launcher_items[model->selected].event ==
                          DesktopMainEventOpenLegacyDesktop;
    canvas_set_color(canvas, ColorBlack);
    if(advanced) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 32, 114, AlignCenter, AlignBottom, "Hold OK Stock");
    }
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

static bool desktop_main_launcher_input(InputEvent* event, void* context) {
    DesktopMainView* main_view = context;
    desktop_main_poweroff_input(main_view, event);
    if(event->key == InputKeyUp && event->type == InputTypeLong) {
        if(main_view->lock_screen_enabled) {
            main_view->callback(DesktopMainEventOpenLockMenu, main_view->context);
        }
        return true;
    }
    const bool short_press = event->type == InputTypeShort;
    if(!short_press && event->type != InputTypeLong && event->type != InputTypeRepeat) {
        return true;
    }

    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    const bool advanced = model->page == DesktopLauncherPageAdvanced;
    const DesktopLauncherItem* items = advanced ? advanced_items : launcher_items;
    const size_t count = advanced ? COUNT_OF(advanced_items) : COUNT_OF(launcher_items);
    size_t* selected = advanced ? &model->advanced_selected : &model->selected;
    const DesktopEvent action = items[*selected].event;
    bool update = false;
    bool dispatch = false;
    if(model->page == DesktopLauncherPageSaver) {
        if(short_press && event->key == InputKeyOk) {
            model->page = DesktopLauncherPageHome;
            update = true;
        }
    } else if(short_press && event->key == InputKeyBack) {
        if(advanced) {
            model->page = DesktopLauncherPageHome;
            update = true;
        } else if(main_view->lock_screen_enabled) {
            model->page = DesktopLauncherPageSaver;
            desktop_main_clock_tick(&model->clock_stamp);
            update = true;
        }
    } else if(event->key == InputKeyDown || (short_press && event->key == InputKeyUp)) {
        const size_t step = event->key == InputKeyUp ? count - 1 : 1;
        *selected = (*selected + step) % count;
        update = true;
    } else if(event->key == InputKeyOk) {
        if(action == DesktopMainEventOpenLegacyDesktop) {
            if(short_press) {
                model->page = DesktopLauncherPageAdvanced;
                model->advanced_selected = 0;
                update = true;
            }
            dispatch = event->type == InputTypeLong;
        } else {
            dispatch = short_press;
        }
    }
    view_commit_model(main_view->launcher_view, update);
    if(dispatch) {
        main_view->callback(action, main_view->context);
    }
    return true;
}

void desktop_main_set_callback(
    DesktopMainView* main_view,
    DesktopMainViewCallback callback,
    void* context) {
    furi_assert(main_view);
    furi_assert(callback);
    main_view->callback = callback;
    main_view->context = context;
}

View* desktop_main_get_view(DesktopMainView* main_view) {
    furi_assert(main_view);
    return main_view->view;
}

View* desktop_main_get_launcher_view(DesktopMainView* main_view) {
    return main_view->launcher_view;
}

void desktop_main_reset_launcher(DesktopMainView* main_view) {
    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    *model = (DesktopLauncherModel){0};
    view_commit_model(main_view->launcher_view, true);
}

void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode) {
    furi_assert(main_view);
    main_view->dummy_mode = dummy_mode;
}

void desktop_main_set_lock_screen_state(DesktopMainView* main_view, bool enabled) {
    furi_assert(main_view);
    main_view->lock_screen_enabled = enabled;
    if(!enabled) {
        DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
        const bool update = model->page == DesktopLauncherPageSaver;
        if(update) {
            model->page = DesktopLauncherPageHome;
        }
        view_commit_model(main_view->launcher_view, update);
    }
}

void desktop_main_update_clock(DesktopMainView* main_view) {
    furi_assert(main_view);
    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    const bool update = model->page == DesktopLauncherPageSaver &&
                        desktop_main_clock_tick(&model->clock_stamp);
    view_commit_model(main_view->launcher_view, update);
}

static bool desktop_main_input_callback(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    DesktopMainView* main_view = context;

    if(main_view->dummy_mode == false) {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyOk) {
                main_view->callback(DesktopMainEventOpenMenu, main_view->context);
            } else if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventOpenLockMenu, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopMainEventOpenArchive, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopMainEventOpenFavoriteLeftShort, main_view->context);
            }
            // Right key short is handled by animation manager
        } else if(event->type == InputTypeLong) {
            if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventLock, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopMainEventOpenDebug, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopMainEventOpenFavoriteLeftLong, main_view->context);
            } else if(event->key == InputKeyRight) {
                main_view->callback(DesktopMainEventOpenFavoriteRightLong, main_view->context);
            }
        }
    } else {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyOk) {
                main_view->callback(DesktopDummyEventOpenOk, main_view->context);
            } else if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventOpenLockMenu, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopDummyEventOpenDown, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopDummyEventOpenLeft, main_view->context);
            }
            // Right key short is handled by animation manager
        }
    }

    desktop_main_poweroff_input(main_view, event);
    if(event->key == InputKeyBack && event->type == InputTypeShort) {
        main_view->callback(DesktopMainEventOpenLauncher, main_view->context);
    }

    return true;
}

DesktopMainView* desktop_main_alloc(void) {
    DesktopMainView* main_view = malloc(sizeof(DesktopMainView));
    main_view->lock_screen_enabled = true;

    main_view->view = view_alloc();
    view_set_context(main_view->view, main_view);
    view_set_input_callback(main_view->view, desktop_main_input_callback);
    view_set_exit_callback(main_view->view, desktop_main_exit);
    main_view->launcher_view = view_alloc();
    view_set_context(main_view->launcher_view, main_view);
    view_set_orientation(main_view->launcher_view, ViewOrientationVertical);
    view_set_draw_callback(main_view->launcher_view, desktop_main_launcher_draw);
    view_set_input_callback(main_view->launcher_view, desktop_main_launcher_input);
    view_set_exit_callback(main_view->launcher_view, desktop_main_exit);
    view_allocate_model(
        main_view->launcher_view, ViewModelTypeLocking, sizeof(DesktopLauncherModel));
    desktop_main_reset_launcher(main_view);

    main_view->poweroff_timer =
        furi_timer_alloc(desktop_main_poweroff_timer_callback, FuriTimerTypeOnce, main_view);

    return main_view;
}

void desktop_main_free(DesktopMainView* main_view) {
    furi_assert(main_view);
    view_free(main_view->view);
    view_free(main_view->launcher_view);
    furi_timer_free(main_view->poweroff_timer);
    free(main_view);
}
