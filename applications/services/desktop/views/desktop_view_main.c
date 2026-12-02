#include <furi.h>
#include <furi_hal_rtc.h>
#include <assets_icons.h>
#include <locale/locale.h>

#include "desktop_view_main.h"
#include "../desktop_settings.h"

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

// Portrait launcher list geometry, see documentation/UI-Kit.md
#define DESKTOP_LAUNCHER_ROWS        (5)
#define DESKTOP_LAUNCHER_ROW_Y       (22)
#define DESKTOP_LAUNCHER_ROW_PITCH   (16)
#define DESKTOP_LAUNCHER_LABEL_X     (8)
#define DESKTOP_LAUNCHER_LABEL_WIDTH (51)
// Scroll track on the right edge, beside the focus box (x = 3..60)
#define DESKTOP_LAUNCHER_TRACK_X     (62)
#define DESKTOP_LAUNCHER_TRACK_Y     (DESKTOP_LAUNCHER_ROW_Y)
#define DESKTOP_LAUNCHER_TRACK_H     (DESKTOP_LAUNCHER_ROWS * DESKTOP_LAUNCHER_ROW_PITCH - 1)
#define DESKTOP_LAUNCHER_THUMB_MIN_H (6)

typedef enum {
    DesktopLauncherPageHome,
    DesktopLauncherPageSaver,
    DesktopLauncherPageAdvanced,
} DesktopLauncherPage;

typedef struct {
    size_t selected;
    size_t scroll;
    size_t advanced_selected;
    size_t advanced_scroll;
    DesktopLauncherPage page;
    uint16_t clock_stamp;
    uint8_t items[DESKTOP_HOME_ITEM_COUNT];
    size_t item_count;
} DesktopLauncherModel;

typedef struct {
    const char* label;
    DesktopEvent event;
} DesktopLauncherItem;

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

// Subtle scroll indicator: a dotted 1 px track with a 2 px thumb at x = 62..63
static void desktop_main_draw_scrollbar(Canvas* canvas, size_t scroll, size_t count) {
    if(count <= DESKTOP_LAUNCHER_ROWS) return;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 0; y < DESKTOP_LAUNCHER_TRACK_H; y += 2) {
        canvas_draw_dot(canvas, DESKTOP_LAUNCHER_TRACK_X + 1, DESKTOP_LAUNCHER_TRACK_Y + y);
    }
    int32_t thumb_h = DESKTOP_LAUNCHER_TRACK_H * DESKTOP_LAUNCHER_ROWS / (int32_t)count;
    if(thumb_h < DESKTOP_LAUNCHER_THUMB_MIN_H) thumb_h = DESKTOP_LAUNCHER_THUMB_MIN_H;
    const size_t max_scroll = count - DESKTOP_LAUNCHER_ROWS;
    if(scroll > max_scroll) scroll = max_scroll;
    const int32_t thumb_y = DESKTOP_LAUNCHER_TRACK_Y + (DESKTOP_LAUNCHER_TRACK_H - thumb_h) *
                                                           (int32_t)scroll / (int32_t)max_scroll;
    canvas_draw_box(canvas, DESKTOP_LAUNCHER_TRACK_X, thumb_y, 2, thumb_h);
}

// One launcher row: 58 x 15 focus box at x = 3, radius 4, label at x = 8
static void desktop_main_draw_row(Canvas* canvas, size_t row, bool focused, const char* label) {
    const int32_t y = DESKTOP_LAUNCHER_ROW_Y + (int32_t)row * DESKTOP_LAUNCHER_ROW_PITCH;
    canvas_set_color(canvas, ColorBlack);
    if(focused) {
        canvas_draw_rbox(canvas, 3, y, 58, 15, 4);
        canvas_set_color(canvas, ColorWhite);
    }
    // Fall back to the body font for labels wider than the row budget
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, label) > DESKTOP_LAUNCHER_LABEL_WIDTH) {
        canvas_set_font(canvas, FontSecondary);
    }
    canvas_draw_str_aligned(
        canvas, DESKTOP_LAUNCHER_LABEL_X, y + 7, AlignLeft, AlignCenter, label);
}

// Footer: position counter in the left slot, Open and Back icons
static void desktop_main_draw_footer(Canvas* canvas, size_t selected, size_t count) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(count > DESKTOP_LAUNCHER_ROWS) {
        char position[8];
        snprintf(
            position,
            sizeof(position),
            "%u/%u",
            (unsigned)((selected + 1) % 100),
            (unsigned)(count % 100));
        canvas_draw_str(canvas, 4, 126, position);
    }
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

static void desktop_main_advanced_draw(Canvas* canvas, const DesktopLauncherModel* model) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Advanced");
    canvas_draw_line(canvas, 4, 15, 59, 15);

    const size_t count = COUNT_OF(advanced_items);
    for(size_t row = 0; row < DESKTOP_LAUNCHER_ROWS; row++) {
        const size_t i = model->advanced_scroll + row;
        if(i >= count) break;
        desktop_main_draw_row(canvas, row, i == model->advanced_selected, advanced_items[i].label);
    }
    desktop_main_draw_scrollbar(canvas, model->advanced_scroll, count);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(model->advanced_selected < count &&
       advanced_items[model->advanced_selected].event == DesktopMainEventOpenMenu) {
        canvas_draw_str_aligned(canvas, 32, 114, AlignCenter, AlignBottom, "Via Full Menu");
    }
    desktop_main_draw_footer(canvas, model->advanced_selected, count);
}

static void desktop_main_launcher_draw(Canvas* canvas, void* context) {
    const DesktopLauncherModel* model = context;
    if(model->page == DesktopLauncherPageAdvanced) {
        desktop_main_advanced_draw(canvas, model);
        return;
    }

    if(model->page == DesktopLauncherPageSaver) {
        desktop_main_draw_saver(canvas, NULL);
        return;
    }

    desktop_main_draw_heading(canvas);
    for(size_t row = 0; row < DESKTOP_LAUNCHER_ROWS; row++) {
        const size_t i = model->scroll + row;
        if(i >= model->item_count) break;
        const DesktopHomeItemInfo* info = desktop_settings_home_item(model->items[i]);
        if(!info) continue;
        desktop_main_draw_row(canvas, row, i == model->selected, info->label);
    }
    desktop_main_draw_scrollbar(canvas, model->scroll, model->item_count);

    const bool advanced = model->selected < model->item_count &&
                          model->items[model->selected] == DesktopHomeItemAdvanced;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(advanced) {
        canvas_draw_str_aligned(canvas, 32, 114, AlignCenter, AlignBottom, "Hold OK Stock");
    }
    desktop_main_draw_footer(canvas, model->selected, model->item_count);
}

// Keep the focused row of a list inside its visible window
static void desktop_main_list_follow(size_t selected, size_t* scroll, size_t count) {
    if(count <= DESKTOP_LAUNCHER_ROWS) {
        *scroll = 0;
        return;
    }
    if(selected < *scroll) {
        *scroll = selected;
    } else if(selected >= *scroll + DESKTOP_LAUNCHER_ROWS) {
        *scroll = selected - (DESKTOP_LAUNCHER_ROWS - 1);
    }
    const size_t max_scroll = count - DESKTOP_LAUNCHER_ROWS;
    if(*scroll > max_scroll) *scroll = max_scroll;
}

static void desktop_main_launcher_follow(DesktopLauncherModel* model) {
    desktop_main_list_follow(model->selected, &model->scroll, model->item_count);
    desktop_main_list_follow(
        model->advanced_selected, &model->advanced_scroll, COUNT_OF(advanced_items));
}

static void desktop_main_open_advanced(DesktopLauncherModel* model) {
    model->page = DesktopLauncherPageAdvanced;
    model->advanced_selected = 0;
    model->advanced_scroll = 0;
}

static bool desktop_main_launcher_input(InputEvent* event, void* context) {
    DesktopMainView* main_view = context;
    desktop_main_poweroff_input(main_view, event);
    // Hold Up locks when the lock screen is on; otherwise Up repeats like Down
    if(main_view->lock_screen_enabled && event->key == InputKeyUp &&
       (event->type == InputTypeLong || event->type == InputTypeRepeat)) {
        if(event->type == InputTypeLong) {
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
    const size_t count = advanced ? COUNT_OF(advanced_items) : model->item_count;
    size_t* selected = advanced ? &model->advanced_selected : &model->selected;
    if(count == 0) {
        view_commit_model(main_view->launcher_view, false);
        return true;
    }
    if(*selected >= count) *selected = 0;
    DesktopEvent action;
    if(advanced) {
        action = advanced_items[*selected].event;
    } else if(model->items[*selected] == DesktopHomeItemAdvanced) {
        action = DesktopMainEventOpenLegacyDesktop;
    } else {
        action = (DesktopEvent)(DesktopMainEventOpenHomeItem + model->items[*selected]);
    }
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
    } else if(event->key == InputKeyDown || event->key == InputKeyUp) {
        const size_t step = event->key == InputKeyUp ? count - 1 : 1;
        *selected = (*selected + step) % count;
        desktop_main_launcher_follow(model);
        update = true;
    } else if(short_press && event->key == InputKeyRight) {
        // Right opens Advanced from anywhere on the home list
        if(!advanced) {
            desktop_main_open_advanced(model);
            update = true;
        }
    } else if(short_press && event->key == InputKeyLeft) {
        // Left goes back to Home from Advanced, or to the top of the home list
        if(advanced) {
            model->page = DesktopLauncherPageHome;
        } else {
            model->selected = 0;
            desktop_main_launcher_follow(model);
        }
        update = true;
    } else if(event->key == InputKeyOk) {
        if(action == DesktopMainEventOpenLegacyDesktop) {
            if(short_press) {
                desktop_main_open_advanced(model);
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
    model->selected = 0;
    model->scroll = 0;
    model->advanced_selected = 0;
    model->advanced_scroll = 0;
    model->page = DesktopLauncherPageHome;
    model->clock_stamp = 0;
    view_commit_model(main_view->launcher_view, true);
}

void desktop_main_set_home_config(
    DesktopMainView* main_view,
    const uint8_t* home_order,
    uint32_t home_visible_mask) {
    furi_assert(main_view);
    furi_assert(home_order);

    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    const uint8_t previous = model->selected < model->item_count ? model->items[model->selected] :
                                                                   DesktopHomeItemNumber;

    bool seen[DESKTOP_HOME_ITEM_COUNT] = {false};
    size_t count = 0;
    for(size_t i = 0; i < DESKTOP_HOME_ITEM_COUNT; i++) {
        const uint8_t id = home_order[i];
        if(id >= DESKTOP_HOME_ITEM_COUNT || seen[id]) continue;
        seen[id] = true;
        if(home_visible_mask & DESKTOP_HOME_ITEM_BIT(id)) {
            model->items[count++] = id;
        }
    }
    if(count == 0) {
        model->items[count++] = DesktopHomeItemAdvanced;
    }
    model->item_count = count;

    // Keep focus on the same item when it is still shown
    model->selected = 0;
    for(size_t i = 0; i < count; i++) {
        if(model->items[i] == previous) {
            model->selected = i;
            break;
        }
    }
    desktop_main_launcher_follow(model);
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
