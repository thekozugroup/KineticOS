#include <furi.h>
#include <furi_hal_rtc.h>
#include <assets_icons.h>
#include <applications.h>
#include <gui/elements.h>
#include <gui/kinetic_orientation.h>
#include <locale/locale.h>
#include <storage/storage.h>
#include <string.h>
#include <strings.h>

#include "desktop_view_main.h"
#include "../desktop_settings.h"

struct DesktopMainView {
    View* launcher_view;
    DesktopMainViewCallback callback;
    void* context;
    FuriTimer* poweroff_timer;
    bool dummy_mode;
    bool lock_screen_enabled;
    bool horizontal;
    bool ok_swallow;
    bool launch_pending;
    char launch_target[64];
};

#define DESKTOP_MAIN_VIEW_POWEROFF_TIMEOUT 5000

// Launcher list geometry, see documentation/UI-Kit.md. The launcher defaults to the
// Kinetic portrait kit; holding OK rotates it to the typical horizontal layout.
// The choice is kept between reboots in a small keyfile under /int.
#define DESKTOP_ORIENT_DIR  "/int/apps_data/kineticos"
#define DESKTOP_ORIENT_FILE "/int/apps_data/kineticos/orient"

#define DESKTOP_PORTRAIT_ROWS      (5)
#define DESKTOP_PORTRAIT_ROW_Y     (22)
#define DESKTOP_PORTRAIT_ROW_PITCH (16)
#define DESKTOP_PORTRAIT_ROW_H     (15)

typedef struct {
    bool horizontal;
    int32_t width; // canvas width for the current orientation
    int32_t heading_rule_x;
    int32_t rows; // visible rows in the list window
    int32_t row_y;
    int32_t row_pitch;
    int32_t row_h;
    int32_t row_box_w;
    int32_t track_x;
    int32_t label_width; // widest label that fits a row at the primary font
    int32_t foot_icon_y; // -1 hides the footer icons (horizontal keeps the strip clear)
    int32_t foot_icon_x1;
    int32_t foot_icon_x2;
} DesktopLauncherGeom;

static DesktopLauncherGeom desktop_main_geom(bool horizontal) {
    DesktopLauncherGeom g;
    g.horizontal = horizontal;
    if(horizontal) {
        g.width = 128;
        g.heading_rule_x = 123;
        g.rows = 3;
        g.row_y = 17;
        g.row_pitch = 13;
        g.row_h = 12;
        g.row_box_w = 121;
        g.track_x = 126;
        g.label_width = 106;
        g.foot_icon_y = -1;
        g.foot_icon_x1 = -1;
        g.foot_icon_x2 = -1;
    } else {
        g.width = 64;
        g.heading_rule_x = 59;
        g.rows = DESKTOP_PORTRAIT_ROWS;
        g.row_y = DESKTOP_PORTRAIT_ROW_Y;
        g.row_pitch = DESKTOP_PORTRAIT_ROW_PITCH;
        g.row_h = DESKTOP_PORTRAIT_ROW_H;
        g.row_box_w = 58;
        g.track_x = 62;
        g.label_width = 51;
        g.foot_icon_y = 116;
        g.foot_icon_x1 = 26;
        g.foot_icon_x2 = 49;
    }
    return g;
}

static void desktop_main_orient_save(bool horizontal) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage_common_exists(storage, DESKTOP_ORIENT_DIR)) {
        storage_common_mkdir(storage, DESKTOP_ORIENT_DIR);
    }
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DESKTOP_ORIENT_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        const char byte = horizontal ? 'w' : 'p';
        storage_file_write(file, &byte, 1);
        storage_file_sync(file);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static bool desktop_main_orient_load(void) {
    bool horizontal = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DESKTOP_ORIENT_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char byte = 0;
        if(storage_file_read(file, &byte, 1) == 1) {
            horizontal = (byte == 'w');
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return horizontal;
}

typedef enum {
    DesktopLauncherPageHome,
    DesktopLauncherPageSaver,
    DesktopLauncherPageAdvanced,
    DesktopLauncherPageApps,
} DesktopLauncherPage;

// Flat Apps page: one row per app, no loader-menu or category hops.
// Names for built-ins come from the firmware manifest; installed .faps keep
// their filename, and a manifest match re-labels them with the official name.
// The launcher view model is one heap block, so the list stays small. Sixty-four
// rows covers every app that ships with the firmware.
#define DESKTOP_APPS_MAX_NAMES   (64)
#define DESKTOP_APPS_NAME_BYTES  (24)
// No trailing slash: Fatfs rejects paths ending in '/' and paths with '//'
#define DESKTOP_APPS_PREFIX      "/ext/apps"

typedef struct {
    size_t selected;
    size_t scroll;
    size_t advanced_selected;
    size_t advanced_scroll;
    DesktopLauncherPage page;
    uint16_t clock_stamp;
    uint8_t items[DESKTOP_HOME_ITEM_COUNT];
    size_t item_count;
    bool horizontal;
    size_t apps_count;
    size_t apps_selected;
    size_t apps_scroll;
    DesktopLockStyle lock_style;
    char lock_message[DESKTOP_LOCK_MESSAGE_MAX];
} DesktopLauncherModel;

// One launcher view model is a single heap block, so the app list lives in
// file-static storage instead: the desktop service runs one instance, and both
// the scan (input callback) and the draw read it under the view model lock.
static char apps_names[DESKTOP_APPS_MAX_NAMES][DESKTOP_APPS_NAME_BYTES];
static char apps_paths[DESKTOP_APPS_MAX_NAMES][64];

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
    {"Apps", DesktopMainEventOpenAppsPage},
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

// Heading: left-aligned title and rule, like every Kinetic screen
static void
    desktop_main_draw_heading(Canvas* canvas, const DesktopLauncherGeom* g, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, title);
    canvas_draw_line(canvas, 4, 15, g->heading_rule_x, 15);
}

bool desktop_main_clock_tick(uint16_t* clock_stamp) {
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);
    const uint16_t stamp = datetime.hour * 60 + datetime.minute;
    const bool changed = *clock_stamp != stamp;
    *clock_stamp = stamp;
    return changed;
}

static void desktop_main_saver_time(char* time, size_t size) {
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);
    if(locale_get_time_format() == LocaleTimeFormat12h) {
        uint8_t hour = datetime.hour % 12;
        snprintf(time, size, "%u:%02u", hour ? hour : 12, datetime.minute);
    } else {
        snprintf(time, size, "%02u:%02u", datetime.hour, datetime.minute);
    }
}

// Wide saver (128x64): the time is centred on the canvas and the label or card
// message sits under it. canvas_width() reports the rotated size, so this one
// drawer serves the wide launcher's saver page and the wide lock screen.
static void desktop_main_draw_saver_wide(
    Canvas* canvas,
    const char* hint,
    DesktopLockStyle style,
    const char* message,
    const char* time) {
    const int32_t width = (int32_t)canvas_width(canvas);
    const int32_t height = (int32_t)canvas_height(canvas);
    const int32_t center_x = width / 2;

    canvas_set_color(canvas, ColorBlack);

    if(style == DesktopLockStyleDots) {
        for(int32_t y = 4; y < height - 4; y += 4) {
            for(int32_t x = 2 + (y % 8 ? 2 : 0); x < width - 2; x += 4) {
                canvas_draw_dot(canvas, x, y);
            }
        }
    }

    if(style == DesktopLockStyleCard) {
        canvas_draw_rframe(canvas, 4, 4, width - 8, height - 8, 6);
    }

    // Measure the time in its own font first: the label is placed from its width
    canvas_set_font(canvas, FontBigNumbers);
    const int32_t big_h = (int32_t)canvas_current_font_height(canvas);
    const int32_t time_w = (int32_t)canvas_string_width(canvas, time);
    int32_t time_y = (height - big_h) / 2;
    if(style == DesktopLockStyleClock) {
        // Time and label as one block, centred vertically
        time_y = (height - (big_h + 4 + 8)) / 2;
    } else if(style == DesktopLockStyleCard) {
        time_y = 10;
    }
    canvas_draw_str_aligned(canvas, center_x, time_y, AlignCenter, AlignTop, time);

    if(style == DesktopLockStyleClock) {
        // Kinetic label left-aligned under the time block
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, center_x - time_w / 2, time_y + big_h + 4, AlignLeft, AlignTop, "Kinetic");
    } else if(style == DesktopLockStyleCard) {
        canvas_set_font(canvas, FontSecondary);
        if(message && message[0]) {
            FuriString* text = furi_string_alloc_set(message);
            elements_multiline_text_aligned(
                canvas, center_x, time_y + big_h + 5, AlignCenter, AlignTop,
                furi_string_get_cstr(text));
            furi_string_free(text);
        } else {
            canvas_draw_str_aligned(
                canvas, center_x, time_y + big_h + 6, AlignCenter, AlignTop, "No message yet");
        }
    }

    if(hint) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, center_x, height - 6, AlignCenter, AlignBottom, hint);
    }
}

void desktop_main_draw_saver(
    Canvas* canvas,
    const char* hint,
    DesktopLockStyle style,
    const char* message) {
    char time[8];
    desktop_main_saver_time(time, sizeof(time));

    // Portrait canvas is 64 px wide, the wide layout is 128 px
    if(canvas_width(canvas) > 64) {
        desktop_main_draw_saver_wide(canvas, hint, style, message, time);
        return;
    }

    canvas_set_color(canvas, ColorBlack);

    if(style == DesktopLockStyleDots) {
        // Even dotted field behind the clock
        for(int32_t y = 4; y < 124; y += 4) {
            for(int32_t x = 2 + (y % 8 ? 2 : 0); x < 62; x += 4) {
                canvas_draw_dot(canvas, x, y);
            }
        }
    }

    if(style == DesktopLockStyleCard) {
        canvas_draw_rframe(canvas, 4, 34, 56, 60, 6);
    }

    // Time lockup centered; style decides what sits under it
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 32, 48, AlignCenter, AlignTop, time);

    if(style == DesktopLockStyleClock) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 4, 78, AlignLeft, AlignTop, "Kinetic");
    } else if(style == DesktopLockStyleCard) {
        canvas_set_font(canvas, FontSecondary);
        if(message && message[0]) {
            FuriString* text = furi_string_alloc_set(message);
            elements_multiline_text_aligned(canvas, 32, 78, AlignCenter, AlignTop,
                                            furi_string_get_cstr(text));
            furi_string_free(text);
        } else {
            canvas_draw_str_aligned(canvas, 32, 80, AlignCenter, AlignTop, "No message yet");
        }
    }

    if(hint) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 32, 119, AlignCenter, AlignBottom, hint);
    }
}

// Subtle scroll indicator: a dotted 1 px track with a 2 px thumb
static void
    desktop_main_draw_scrollbar(Canvas* canvas, const DesktopLauncherGeom* g, size_t scroll,
                                size_t count) {
    if(count <= (size_t)g->rows) return;
    const int32_t track_h = g->rows * g->row_pitch - 1;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 0; y < track_h; y += 2) {
        canvas_draw_dot(canvas, g->track_x + 1, g->row_y + y);
    }
    int32_t thumb_h = track_h * g->rows / (int32_t)count;
    if(thumb_h < 6) thumb_h = 6;
    const size_t max_scroll = count - (size_t)g->rows;
    if(scroll > max_scroll) scroll = max_scroll;
    const int32_t thumb_y =
        g->row_y + (track_h - thumb_h) * (int32_t)scroll / (int32_t)max_scroll;
    canvas_draw_box(canvas, g->track_x, thumb_y, 2, thumb_h);
}

// One launcher row: focus box radius 4 at x = 3, label at x = 8.
// The caller measures the whole page once and passes a single font choice, so every
// row in a list matches. A per-row check made one long name render smaller than its
// neighbours.
static void desktop_main_draw_row(
    Canvas* canvas,
    const DesktopLauncherGeom* g,
    size_t row,
    bool focused,
    const char* label,
    bool small_font) {
    const int32_t y = g->row_y + (int32_t)row * g->row_pitch;
    canvas_set_color(canvas, ColorBlack);
    if(focused) {
        canvas_draw_rbox(canvas, 3, y, g->row_box_w, g->row_h, 4);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_set_font(canvas, small_font ? FontSecondary : FontPrimary);
    canvas_draw_str_aligned(canvas, 8, y + g->row_h / 2, AlignLeft, AlignCenter, label);
}

// True when ANY label in the whole list is too wide for the primary font.
// The decision must cover the full list, not the visible window: a per-window
// check made rows change font as the user scrolled past a long label.
typedef const char* (*DesktopLauncherLabelGetter)(size_t index, void* context);

static bool desktop_main_list_needs_small_font(
    Canvas* canvas,
    const DesktopLauncherGeom* g,
    size_t count,
    DesktopLauncherLabelGetter get_label,
    void* context) {
    canvas_set_font(canvas, FontPrimary);
    for(size_t i = 0; i < count; i++) {
        const char* label = get_label(i, context);
        if(label && canvas_string_width(canvas, label) > g->label_width) return true;
    }
    return false;
}

// Footer: position counter in the left slot, and in portrait the Open and Back icons
static void
    desktop_main_draw_footer(Canvas* canvas, const DesktopLauncherGeom* g, size_t selected,
                             size_t count) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(count > (size_t)g->rows) {
        char position[8];
        snprintf(
            position,
            sizeof(position),
            "%u/%u",
            (unsigned)((selected + 1) % 100),
            (unsigned)(count % 100));
        if(g->horizontal) {
            canvas_draw_str_aligned(canvas, 124, 62, AlignRight, AlignBottom, position);
        } else {
            canvas_draw_str(canvas, 4, 126, position);
        }
    }
    if(g->foot_icon_y >= 0) {
        canvas_draw_icon(canvas, g->foot_icon_x1, g->foot_icon_y, &I_KineticActionNext_12x12);
        canvas_draw_icon(canvas, g->foot_icon_x2, g->foot_icon_y, &I_KineticActionBack_12x12);
    }
}

// ---- Flat Apps page -------------------------------------------------------
// One row per app: .faps found on the SD card (relabelled from the firmware
// manifest when one matches) plus the built-in apps. No loader-menu hop and
// no category folders, so every app is one screen away from Home.

static const char* desktop_main_manifest_name_for_path(const char* path) {
    const char* base = strrchr(path, '/');
    base = base ? base + 1 : path;
    for(size_t i = 0; i < FLIPPER_EXTERNAL_APPS_COUNT; i++) {
        const char* mbase = strrchr(FLIPPER_EXTERNAL_APPS[i].path, '/');
        mbase = mbase ? mbase + 1 : FLIPPER_EXTERNAL_APPS[i].path;
        if(strcasecmp(mbase, base) == 0) return FLIPPER_EXTERNAL_APPS[i].name;
    }
    return NULL;
}

static void desktop_main_app_label(char* dst, const char* path) {
    const char* manifest = desktop_main_manifest_name_for_path(path);
    if(manifest) {
        strlcpy(dst, manifest, DESKTOP_APPS_NAME_BYTES);
        return;
    }
    const char* base = strrchr(path, '/');
    base = base ? base + 1 : path;
    strlcpy(dst, base, DESKTOP_APPS_NAME_BYTES);
    // Trim the .fap extension so "Snake Game.fap" reads "Snake Game"
    char* dot = strrchr(dst, '.');
    if(dot && strcasecmp(dot, ".fap") == 0) *dot = '\0';
    // Underscores read as typos in a label
    for(char* c = dst; *c; c++) {
        if(*c == '_') *c = ' ';
    }
}

static void desktop_main_app_insert(DesktopLauncherModel* model, const char* label, const char* path) {
    if(model->apps_count >= DESKTOP_APPS_MAX_NAMES) return;
    size_t pos = model->apps_count;
    while(pos > 0 && strcasecmp(apps_names[pos - 1], label) > 0) {
        memcpy(apps_names[pos], apps_names[pos - 1], DESKTOP_APPS_NAME_BYTES);
        memcpy(apps_paths[pos], apps_paths[pos - 1], 64);
        pos--;
    }
    strlcpy(apps_names[pos], label, DESKTOP_APPS_NAME_BYTES);
    strlcpy(apps_paths[pos], path, 64);
    model->apps_count++;
}

static void desktop_main_scan_dir(
    Storage* storage,
    DesktopLauncherModel* model,
    const char* dir) {
    File* handle = storage_file_alloc(storage);
    if(storage_dir_open(handle, dir)) {
        FileInfo info;
        char name[128];
        while(storage_dir_read(handle, &info, name, sizeof(name))) {
            if(name[0] == '.') continue; // dotfiles and macOS "._" files
            if(model->apps_count >= DESKTOP_APPS_MAX_NAMES) break;
            if(file_info_is_dir(&info)) {
                FuriString* sub = furi_string_alloc_printf("%s/%s", dir, name);
                desktop_main_scan_dir(storage, model, furi_string_get_cstr(sub));
                furi_string_free(sub);
            } else {
                const size_t len = strlen(name);
                if(len <= 4 || strcasecmp(name + len - 4, ".fap") != 0) continue;
                char path[64];
                const int written = snprintf(path, sizeof(path), "%s/%s", dir, name);
                if(written <= 0 || (size_t)written >= sizeof(path)) continue;
                char label[DESKTOP_APPS_NAME_BYTES];
                desktop_main_app_label(label, path);
                desktop_main_app_insert(model, label, path);
            }
        }
    }
    storage_dir_close(handle);
    storage_file_free(handle);
}

static void desktop_main_apps_scan(DesktopLauncherModel* model) {
    model->apps_count = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(storage_common_exists(storage, DESKTOP_APPS_PREFIX)) {
        desktop_main_scan_dir(storage, model, DESKTOP_APPS_PREFIX);
    }
    furi_record_close(RECORD_STORAGE);
    for(size_t i = 0; i < FLIPPER_APPS_COUNT; i++) {
        const char* name = FLIPPER_APPS[i].name;
        if(!name || !name[0]) continue;
        // The loader starts built-ins by their manifest name
        desktop_main_app_insert(model, name, name);
    }
    model->apps_selected = 0;
    model->apps_scroll = 0;
}

static const char* desktop_main_apps_label(size_t index, void* context) {
    UNUSED(context);
    return apps_names[index];
}

static void desktop_main_apps_draw(
    Canvas* canvas,
    const DesktopLauncherGeom* g,
    const DesktopLauncherModel* model) {
    desktop_main_draw_heading(canvas, g, "Apps");

    if(model->apps_count == 0) {
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 32, 46, AlignCenter, AlignBottom, "No apps yet");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 58, AlignCenter, AlignTop, "Copy .fap files to\nSD at /ext/apps");
        desktop_main_draw_footer(canvas, g, 0, 0);
        return;
    }

    const size_t count = model->apps_count;
    const bool small_font =
        desktop_main_list_needs_small_font(canvas, g, count, desktop_main_apps_label, NULL);
    for(size_t row = 0; row < (size_t)g->rows; row++) {
        const size_t i = model->apps_scroll + row;
        if(i >= count) break;
        desktop_main_draw_row(
            canvas, g, row, i == model->apps_selected, apps_names[i], small_font);
    }
    desktop_main_draw_scrollbar(canvas, g, model->apps_scroll, count);
    desktop_main_draw_footer(canvas, g, model->apps_selected, count);
}

static const char* desktop_main_advanced_label(size_t index, void* context) {
    UNUSED(context);
    return advanced_items[index].label;
}

static void desktop_main_advanced_draw(
    Canvas* canvas,
    const DesktopLauncherGeom* g,
    const DesktopLauncherModel* model) {
    desktop_main_draw_heading(canvas, g, "Advanced");

    const size_t count = COUNT_OF(advanced_items);
    const bool small_font =
        desktop_main_list_needs_small_font(canvas, g, count,
                                           desktop_main_advanced_label, NULL);
    for(size_t row = 0; row < (size_t)g->rows; row++) {
        const size_t i = model->advanced_scroll + row;
        if(i >= count) break;
        desktop_main_draw_row(
            canvas, g, row, i == model->advanced_selected, advanced_items[i].label, small_font);
    }
    desktop_main_draw_scrollbar(canvas, g, model->advanced_scroll, count);

    desktop_main_draw_footer(canvas, g, model->advanced_selected, count);
}

static const char* desktop_main_home_label(size_t index, void* context) {
    const DesktopLauncherModel* model = context;
    const DesktopHomeItemInfo* info = desktop_settings_home_item(model->items[index]);
    return info ? info->label : NULL;
}

static void desktop_main_launcher_draw(Canvas* canvas, void* context) {
    const DesktopLauncherModel* model = context;
    const DesktopLauncherGeom geom = desktop_main_geom(model->horizontal);

    if(model->page == DesktopLauncherPageAdvanced) {
        desktop_main_advanced_draw(canvas, &geom, model);
        return;
    }

    if(model->page == DesktopLauncherPageApps) {
        desktop_main_apps_draw(canvas, &geom, model);
        return;
    }

    if(model->page == DesktopLauncherPageSaver) {
        desktop_main_draw_saver(canvas, NULL, model->lock_style, model->lock_message);
        return;
    }

    desktop_main_draw_heading(canvas, &geom, "Kinetic");
    const bool small_font = desktop_main_list_needs_small_font(
        canvas, &geom, model->item_count, desktop_main_home_label, (void*)model);
    for(size_t row = 0; row < (size_t)geom.rows; row++) {
        const size_t i = model->scroll + row;
        if(i >= model->item_count) break;
        const DesktopHomeItemInfo* info = desktop_settings_home_item(model->items[i]);
        if(!info) continue;
        desktop_main_draw_row(canvas, &geom, row, i == model->selected, info->label, small_font);
    }
    desktop_main_draw_scrollbar(canvas, &geom, model->scroll, model->item_count);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        geom.horizontal ? 64 : 32,
        geom.horizontal ? 62 : 114,
        AlignCenter,
        AlignBottom,
        geom.horizontal ? "Hold OK: Portrait" : "Hold OK: Wide");
    desktop_main_draw_footer(canvas, &geom, model->selected, model->item_count);
}

// Keep the focused row of a list inside its visible window
static void desktop_main_list_follow(
    size_t selected,
    size_t* scroll,
    size_t count,
    const DesktopLauncherGeom* g) {
    if(count <= (size_t)g->rows) {
        *scroll = 0;
        return;
    }
    if(selected < *scroll) {
        *scroll = selected;
    } else if(selected >= *scroll + (size_t)g->rows) {
        *scroll = selected - ((size_t)g->rows - 1);
    }
    const size_t max_scroll = count - (size_t)g->rows;
    if(*scroll > max_scroll) *scroll = max_scroll;
}

static void desktop_main_launcher_follow(DesktopLauncherModel* model, bool horizontal) {
    const DesktopLauncherGeom g = desktop_main_geom(horizontal);
    desktop_main_list_follow(model->selected, &model->scroll, model->item_count, &g);
    desktop_main_list_follow(
        model->advanced_selected, &model->advanced_scroll, COUNT_OF(advanced_items), &g);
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
    // Hold OK rotates the launcher between portrait and the wide layout.
    // The matching Short event that follows must not open the focused item.
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        main_view->ok_swallow = true;
        main_view->callback(DesktopMainEventRotateLauncher, main_view->context);
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeShort && main_view->ok_swallow) {
        main_view->ok_swallow = false;
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypePress) {
        main_view->ok_swallow = false;
    }
    const bool short_press = event->type == InputTypeShort;
    if(!short_press && event->type != InputTypeLong && event->type != InputTypeRepeat) {
        return true;
    }

    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    const DesktopLauncherPage page = model->page;

    // The flat Apps page lives inside the launcher view.
    if(page == DesktopLauncherPageApps) {
        const size_t count = model->apps_count;
        if(short_press && event->key == InputKeyBack) {
            model->page = DesktopLauncherPageHome;
            view_commit_model(main_view->launcher_view, true);
            return true;
        }
        if(count == 0) {
            view_commit_model(main_view->launcher_view, false);
            return true;
        }
        if(model->apps_selected >= count) model->apps_selected = 0;
        bool update = false;
        if(event->key == InputKeyDown || event->key == InputKeyUp) {
            const size_t step = event->key == InputKeyUp ? count - 1 : 1;
            model->apps_selected = (model->apps_selected + step) % count;
            const DesktopLauncherGeom geom = desktop_main_geom(main_view->horizontal);
            desktop_main_list_follow(model->apps_selected, &model->apps_scroll, count, &geom);
            update = true;
        } else if(short_press && event->key == InputKeyOk) {
            // Hand the chosen path to the scene; the loader starts it there.
            strlcpy(main_view->launch_target, apps_paths[model->apps_selected],
                    sizeof(main_view->launch_target));
            main_view->launch_pending = true;
            view_commit_model(main_view->launcher_view, false);
            main_view->callback(DesktopMainEventLaunchStagedApp, main_view->context);
            return true;
        }
        view_commit_model(main_view->launcher_view, update);
        return true;
    }

    const bool advanced = page == DesktopLauncherPageAdvanced;
    const size_t count = advanced ? COUNT_OF(advanced_items) : model->item_count;
    size_t* selected = advanced ? &model->advanced_selected : &model->selected;
    if(count == 0) {
        view_commit_model(main_view->launcher_view, false);
        return true;
    }
    if(*selected >= count) *selected = 0;
    DesktopEvent action;
    bool opens_apps_page = false;
    if(advanced) {
        action = advanced_items[*selected].event;
        opens_apps_page = (action == DesktopMainEventOpenAppsPage);
    } else if(model->items[*selected] == DesktopHomeItemAdvanced) {
        action = DesktopMainEventOpenAdvancedPage;
    } else if(model->items[*selected] == DesktopHomeItemApps) {
        action = DesktopMainEventOpenAppsPage;
        opens_apps_page = true;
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
        } else if(main_view->lock_screen_enabled && !main_view->horizontal) {
            model->page = DesktopLauncherPageSaver;
            desktop_main_clock_tick(&model->clock_stamp);
            update = true;
        }
    } else if(event->key == InputKeyDown || event->key == InputKeyUp) {
        const size_t step = event->key == InputKeyUp ? count - 1 : 1;
        *selected = (*selected + step) % count;
        desktop_main_launcher_follow(model, main_view->horizontal);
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
            desktop_main_launcher_follow(model, main_view->horizontal);
        }
        update = true;
    } else if(event->key == InputKeyOk) {
        if(!advanced && model->items[*selected] == DesktopHomeItemAdvanced) {
            if(short_press) {
                desktop_main_open_advanced(model);
                update = true;
            }
        } else if(opens_apps_page && short_press) {
            // The Apps page opens inside this view, so scan while the model
            // lock is held; the list is small enough for one pass.
            desktop_main_apps_scan(model);
            model->page = DesktopLauncherPageApps;
            update = true;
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

bool desktop_main_take_staged_app(DesktopMainView* main_view, char* out, size_t out_size) {
    furi_assert(main_view);
    if(!main_view->launch_pending) return false;
    main_view->launch_pending = false;
    strlcpy(out, main_view->launch_target, out_size);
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

View* desktop_main_get_launcher_view(DesktopMainView* main_view) {
    return main_view->launcher_view;
}

bool desktop_main_is_horizontal(DesktopMainView* main_view) {
    return main_view->horizontal;
}

void desktop_main_set_horizontal(DesktopMainView* main_view, bool horizontal) {
    furi_assert(main_view);
    if(main_view->horizontal == horizontal) return;
    main_view->horizontal = horizontal;
    kinetic_orientation_set_wide(horizontal);

    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    model->page = DesktopLauncherPageHome;
    model->horizontal = horizontal;
    desktop_main_launcher_follow(model, horizontal);
    view_commit_model(main_view->launcher_view, true);
    view_set_orientation(
        main_view->launcher_view, horizontal ? ViewOrientationHorizontal : ViewOrientationVertical);
    // The view dispatcher re-reads the orientation on the next switch; force one now
    main_view->callback(DesktopMainEventReloadLauncherView, main_view->context);

    desktop_main_orient_save(horizontal);
}

void desktop_main_load_orientation(DesktopMainView* main_view) {
    furi_assert(main_view);
    const bool horizontal = desktop_main_orient_load();
    main_view->horizontal = horizontal;
    kinetic_orientation_set_wide(horizontal);
    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    model->horizontal = horizontal;
    view_commit_model(main_view->launcher_view, true);
    view_set_orientation(
        main_view->launcher_view, horizontal ? ViewOrientationHorizontal : ViewOrientationVertical);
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
    desktop_main_launcher_follow(model, main_view->horizontal);
    view_commit_model(main_view->launcher_view, true);
}

void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode) {
    furi_assert(main_view);
    main_view->dummy_mode = dummy_mode;
}

void desktop_main_set_lock_look(
    DesktopMainView* main_view,
    DesktopLockStyle style,
    const char* message) {
    furi_assert(main_view);
    DesktopLauncherModel* model = view_get_model(main_view->launcher_view);
    const bool update = model->lock_style != style ||
                        strcmp(model->lock_message, message ? message : "") != 0;
    model->lock_style = style;
    strlcpy(model->lock_message, message ? message : "", sizeof(model->lock_message));
    view_commit_model(main_view->launcher_view, update);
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

DesktopMainView* desktop_main_alloc(void) {
    DesktopMainView* main_view = malloc(sizeof(DesktopMainView));
    main_view->lock_screen_enabled = true;
    main_view->horizontal = false;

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
    view_free(main_view->launcher_view);
    furi_timer_free(main_view->poweroff_timer);
    free(main_view);
}
