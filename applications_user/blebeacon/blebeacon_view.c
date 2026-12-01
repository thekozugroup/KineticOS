#include "blebeacon.h"
#include "blebeacon_scan.h"

#include <gui/canvas.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

/* 64 x 128 portrait layout.
 *   0..14    status chip (full width, 15 px tall, text inset 8 px each side)
 *   18..110  content, 4 px side margin
 *   113      footer rule
 *   115..126 footer icons, 12 x 12: centre = what OK does, right = Back
 */
#define SCREEN_W      64
#define CHIP_H        15
#define CHIP_PAD      8
#define MARGIN        4
#define CONTENT_W     (SCREEN_W - 2 * MARGIN)
#define ROW_H         12
#define FOOTER_RULE_Y 113
#define ICON_Y        115
#define ICON_CENTER_X 26
#define ICON_RIGHT_X  48

typedef struct {
    BleBeaconApp* app;
} BleBeaconViewModel;

typedef enum {
    IconNone,
    IconCheck,
    IconOpen,
    IconChange,
    IconPlay,
    IconStop,
    IconBack,
} FooterIcon;

/* ---- drawing helpers ---- */

static void draw_icon(Canvas* canvas, int32_t x, int32_t y, FooterIcon icon) {
    switch(icon) {
    case IconCheck:
        for(int32_t d = 0; d < 2; d++) {
            canvas_draw_line(canvas, x + 1, y + 6 + d, x + 4, y + 9 + d);
            canvas_draw_line(canvas, x + 4, y + 9 + d, x + 10, y + 3 + d);
        }
        break;
    case IconOpen:
        canvas_draw_box(canvas, x + 1, y + 5, 9, 2);
        canvas_draw_line(canvas, x + 10, y + 5, x + 6, y + 1);
        canvas_draw_line(canvas, x + 10, y + 6, x + 6, y + 10);
        canvas_draw_line(canvas, x + 9, y + 5, x + 6, y + 2);
        canvas_draw_line(canvas, x + 9, y + 6, x + 6, y + 9);
        break;
    case IconChange:
        for(int32_t d = 0; d < 2; d++) {
            /* Up and down chevrons: OK steps to the next value. */
            canvas_draw_line(canvas, x + 2, y + 3 + d, x + 5, y + d);
            canvas_draw_line(canvas, x + 6, y + d, x + 9, y + 3 + d);
            canvas_draw_line(canvas, x + 2, y + 8 - d, x + 5, y + 11 - d);
            canvas_draw_line(canvas, x + 6, y + 11 - d, x + 9, y + 8 - d);
        }
        break;
    case IconPlay:
        for(int32_t i = 0; i < 6; i++) {
            canvas_draw_line(canvas, x + 3 + i, y + 1 + i, x + 3 + i, y + 10 - i);
        }
        break;
    case IconStop:
        canvas_draw_box(canvas, x + 2, y + 2, 8, 8);
        break;
    case IconBack:
        /* Return arrow: head at the top left, hook down the right side. */
        canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
        canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
        canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
        canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
        canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
        break;
    case IconNone:
    default:
        break;
    }
}

/* Shortens `text` in place with ".." until it fits `max_w`. */
static void fit_text(Canvas* canvas, char* text, size_t max_w) {
    size_t len = strlen(text);
    while(len > 2 && canvas_string_width(canvas, text) > max_w) {
        len--;
        text[len] = '\0';
        text[len - 1] = '.';
        if(len >= 2) text[len - 2] = '.';
    }
}

static void draw_chip(Canvas* canvas, const char* text) {
    char buf[20];
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, CHIP_H);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    strlcpy(buf, text, sizeof(buf));
    fit_text(canvas, buf, SCREEN_W - 2 * CHIP_PAD);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, CHIP_H / 2, AlignCenter, AlignCenter, buf);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_footer(Canvas* canvas, FooterIcon center) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, MARGIN, FOOTER_RULE_Y, SCREEN_W - MARGIN - 1, FOOTER_RULE_Y);
    draw_icon(canvas, ICON_CENTER_X, ICON_Y, center);
    draw_icon(canvas, ICON_RIGHT_X, ICON_Y, IconBack);
}

/* Word-wraps `text` into CONTENT_W, left aligned. '\n' starts a new paragraph.
 * Returns the y of the next free baseline. */
static int32_t draw_wrapped(Canvas* canvas, int32_t y, const char* text) {
    char line[32];
    char trial[32];
    line[0] = '\0';
    const char* p = text;
    while(true) {
        while(*p == ' ')
            p++;
        if(*p == '\0' || *p == '\n') {
            if(line[0]) {
                canvas_draw_str(canvas, MARGIN, y, line);
                y += 10;
                line[0] = '\0';
            }
            if(*p == '\0') break;
            y += 5;
            p++;
            continue;
        }
        size_t word_len = strcspn(p, " \n");
        size_t take = word_len < sizeof(line) - 1 ? word_len : sizeof(line) - 1;
        size_t line_len = strlen(line);
        size_t gap = line_len ? 1 : 0;
        bool fits = line_len + gap + take < sizeof(trial);
        if(fits) {
            memcpy(trial, line, line_len);
            if(gap) trial[line_len] = ' ';
            memcpy(trial + line_len + gap, p, take);
            trial[line_len + gap + take] = '\0';
            fits = !line_len || canvas_string_width(canvas, trial) <= CONTENT_W;
        }
        if(fits) {
            memcpy(line, trial, line_len + gap + take + 1);
        } else {
            canvas_draw_str(canvas, MARGIN, y, line);
            y += 10;
            memcpy(line, p, take);
            line[take] = '\0';
        }
        p += word_len;
    }
    return y;
}

/* Draws a name centred on up to two lines, so the whole name stays readable. */
static void draw_name(Canvas* canvas, int32_t y_top, const char* name) {
    char first[BLEBEACON_NAME_MAX + 1];
    char second[BLEBEACON_NAME_MAX + 1];
    canvas_set_font(canvas, FontSecondary);
    if(canvas_string_width(canvas, name) <= CONTENT_W) {
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, y_top + 10, AlignCenter, AlignCenter, name);
        return;
    }
    size_t len = strlen(name);
    size_t split = len;
    strlcpy(first, name, sizeof(first));
    while(split > 1 && canvas_string_width(canvas, first) > CONTENT_W) {
        split--;
        first[split] = '\0';
    }
    strlcpy(second, name + split, sizeof(second));
    fit_text(canvas, second, CONTENT_W);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y_top + 5, AlignCenter, AlignCenter, first);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y_top + 15, AlignCenter, AlignCenter, second);
}

static void draw_row(
    Canvas* canvas,
    int32_t y,
    bool selected,
    const char* label,
    const char* value,
    bool marked) {
    char buf[BLEBEACON_NAME_MAX + 4];
    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_box(canvas, 1, y, SCREEN_W - 2, ROW_H - 1);
        canvas_set_color(canvas, ColorWhite);
    }
    size_t value_w = value ? canvas_string_width(canvas, value) : 0;
    int32_t label_x = MARGIN;
    if(marked) {
        canvas_draw_box(canvas, MARGIN, y + 4, 3, 3);
        label_x += 5;
    }
    strlcpy(buf, label, sizeof(buf));
    fit_text(canvas, buf, (size_t)(SCREEN_W - MARGIN - label_x) - (value_w ? value_w + 3 : 0));
    canvas_draw_str(canvas, label_x, y + 9, buf);
    if(value) {
        canvas_draw_str_aligned(canvas, SCREEN_W - MARGIN, y + 9, AlignRight, AlignBottom, value);
    }
    canvas_set_color(canvas, ColorBlack);
}

/* ---- screens ---- */

static void draw_intro(Canvas* canvas) {
    draw_chip(canvas, "BLE Beacon");
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(canvas, 30, "Advertises your own name only.\nBe considerate around others.");
    draw_footer(canvas, IconCheck);
}

static void draw_menu(Canvas* canvas, const BleBeaconApp* app) {
    const BleBeaconSettings* settings = &app->settings;
    char chip[16];
    char auto_off[8];

    if(app->active) {
        uint32_t left = blebeacon_app_remaining_s(app);
        snprintf(chip, sizeof(chip), "ON %lu:%02lu", left / 60, left % 60);
    } else if(app->radio_error) {
        strlcpy(chip, "No radio", sizeof(chip));
    } else {
        strlcpy(chip, "OFF", sizeof(chip));
    }
    draw_chip(canvas, chip);

    /* The advertised name is always on screen. */
    draw_name(canvas, 18, settings->names[settings->name_idx]);
    canvas_draw_line(canvas, MARGIN, 40, SCREEN_W - MARGIN - 1, 40);

    snprintf(
        auto_off, sizeof(auto_off), "%um", (unsigned)blebeacon_auto_off_min[settings->auto_off_idx]);

    const char* labels[BleBeaconRowCount] = {"Beacon", "Name", "Every", "Auto-off", "Scan"};
    const char* values[BleBeaconRowCount] = {
        app->active ? "On" : "Off",
        NULL,
        blebeacon_interval_label[settings->interval_idx],
        auto_off,
        NULL,
    };
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < BleBeaconRowCount; i++) {
        draw_row(canvas, 43 + ROW_H * i, i == app->menu_cursor, labels[i], values[i], false);
    }

    FooterIcon icon = IconOpen;
    if(app->menu_cursor == BleBeaconRowBeacon) {
        icon = app->active ? IconStop : IconPlay;
    } else if(app->menu_cursor == BleBeaconRowInterval ||
              app->menu_cursor == BleBeaconRowAutoOff) {
        icon = IconChange;
    }
    draw_footer(canvas, icon);
}

static void draw_names(Canvas* canvas, const BleBeaconApp* app) {
    draw_chip(canvas, "Name");
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < BLEBEACON_NAME_SLOTS; i++) {
        draw_row(
            canvas,
            20 + ROW_H * i,
            i == app->names_cursor,
            app->settings.names[i],
            NULL,
            i == app->settings.name_idx);
    }
    draw_wrapped(
        canvas, 82, app->names_cursor == 0 ? "This device's default." : "Hold OK to edit.");
    draw_footer(canvas, IconCheck);
}

static void draw_scan(Canvas* canvas, const BleBeaconApp* app) {
    draw_chip(canvas, "Scan");
    canvas_set_font(canvas, FontSecondary);

    if(!blebeacon_scan_supported()) {
        draw_wrapped(
            canvas,
            30,
            "Not available on this firmware.\nIts radio can advertise but not listen.");
        draw_footer(canvas, IconNone);
        return;
    }

    BleBeaconScanEntry entries[BLEBEACON_SCAN_MAX];
    size_t count = blebeacon_scan_get(entries, BLEBEACON_SCAN_MAX);
    if(count == 0) {
        draw_wrapped(canvas, 30, "Listening...");
    }
    /* Read-only list: name, then address hash and signal strength. */
    size_t first = app->scan_cursor < count ? app->scan_cursor : 0;
    for(size_t i = 0; i < 4 && first + i < count; i++) {
        const BleBeaconScanEntry* entry = &entries[first + i];
        char detail[16];
        int32_t y = 19 + 23 * (int32_t)i;
        snprintf(detail, sizeof(detail), "#%04X", entry->mac_hash);
        draw_row(canvas, y, false, entry->name[0] ? entry->name : "(no name)", NULL, false);
        char rssi[8];
        snprintf(rssi, sizeof(rssi), "%d", entry->rssi);
        draw_row(canvas, y + 10, false, detail, rssi, false);
    }
    draw_footer(canvas, IconNone);
}

static void blebeacon_view_draw(Canvas* canvas, void* model) {
    const BleBeaconViewModel* view_model = model;
    const BleBeaconApp* app = view_model->app;
    canvas_clear(canvas);
    switch(app->screen) {
    case BleBeaconScreenIntro:
        draw_intro(canvas);
        break;
    case BleBeaconScreenNames:
        draw_names(canvas, app);
        break;
    case BleBeaconScreenScan:
        draw_scan(canvas, app);
        break;
    case BleBeaconScreenMenu:
    default:
        draw_menu(canvas, app);
        break;
    }
}

/* ---- input ---- */

static uint8_t step(uint8_t value, uint8_t count, bool forward) {
    return forward ? (uint8_t)((value + 1) % count) : (uint8_t)((value + count - 1) % count);
}

/* Returns true if the event was used. Sets *save / *edit for work that must
 * happen after the model lock is released. */
static bool blebeacon_handle_input(
    BleBeaconApp* app,
    const InputEvent* event,
    bool* save,
    bool* edit) {
    const bool press = event->type == InputTypeShort;
    const bool move = press || event->type == InputTypeRepeat;
    BleBeaconSettings* settings = &app->settings;

    switch(app->screen) {
    case BleBeaconScreenIntro:
        if(press && event->key == InputKeyOk) {
            settings->intro_seen = true;
            app->screen = BleBeaconScreenMenu;
            *save = true;
            return true;
        }
        return false;

    case BleBeaconScreenMenu:
        if(move && (event->key == InputKeyUp || event->key == InputKeyDown)) {
            app->menu_cursor =
                step(app->menu_cursor, BleBeaconRowCount, event->key == InputKeyDown);
            return true;
        }
        if(press && event->key == InputKeyOk) {
            switch(app->menu_cursor) {
            case BleBeaconRowBeacon:
                if(app->active) {
                    blebeacon_app_stop(app);
                } else {
                    blebeacon_app_start(app);
                }
                break;
            case BleBeaconRowName:
                app->names_cursor = settings->name_idx;
                app->screen = BleBeaconScreenNames;
                break;
            case BleBeaconRowInterval:
                settings->interval_idx =
                    step(settings->interval_idx, BLEBEACON_INTERVAL_COUNT, true);
                blebeacon_app_reapply(app);
                *save = true;
                break;
            case BleBeaconRowAutoOff:
                settings->auto_off_idx =
                    step(settings->auto_off_idx, BLEBEACON_AUTO_OFF_COUNT, true);
                /* A new duration starts counting from now. */
                app->started_tick = furi_get_tick();
                *save = true;
                break;
            case BleBeaconRowScan:
                app->scan_cursor = 0;
                app->screen = BleBeaconScreenScan;
                break;
            default:
                break;
            }
            return true;
        }
        return false;

    case BleBeaconScreenNames:
        if(move && (event->key == InputKeyUp || event->key == InputKeyDown)) {
            app->names_cursor =
                step(app->names_cursor, BLEBEACON_NAME_SLOTS, event->key == InputKeyDown);
            return true;
        }
        if(event->key == InputKeyOk && press) {
            settings->name_idx = app->names_cursor;
            blebeacon_app_reapply(app);
            app->screen = BleBeaconScreenMenu;
            *save = true;
            return true;
        }
        if(event->key == InputKeyOk && event->type == InputTypeLong && app->names_cursor > 0) {
            *edit = true;
            return true;
        }
        if(event->key == InputKeyBack && press) {
            app->screen = BleBeaconScreenMenu;
            return true;
        }
        return false;

    case BleBeaconScreenScan:
        if(move && event->key == InputKeyDown) {
            if(app->scan_cursor + 1 < BLEBEACON_SCAN_MAX) app->scan_cursor++;
            return true;
        }
        if(move && event->key == InputKeyUp) {
            if(app->scan_cursor > 0) app->scan_cursor--;
            return true;
        }
        if(event->key == InputKeyBack && press) {
            app->screen = BleBeaconScreenMenu;
            return true;
        }
        return false;

    default:
        return false;
    }
}

static bool blebeacon_view_input(InputEvent* event, void* context) {
    BleBeaconApp* app = context;
    bool used = false;
    bool save = false;
    bool edit = false;
    with_view_model(
        app->view,
        BleBeaconViewModel * model,
        { used = blebeacon_handle_input(model->app, event, &save, &edit); },
        used);
    if(save) view_dispatcher_send_custom_event(app->view_dispatcher, BleBeaconEventSave);
    if(edit) view_dispatcher_send_custom_event(app->view_dispatcher, BleBeaconEventEditName);
    return used;
}

/* ---- lifecycle ---- */

View* blebeacon_view_alloc(BleBeaconApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(BleBeaconViewModel));
    with_view_model(view, BleBeaconViewModel * model, { model->app = app; }, false);
    view_set_context(view, app);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, blebeacon_view_draw);
    view_set_input_callback(view, blebeacon_view_input);
    return view;
}

void blebeacon_view_free(View* view) {
    view_free(view);
}
