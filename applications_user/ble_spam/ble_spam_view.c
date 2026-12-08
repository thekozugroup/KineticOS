#include "ble_spam.h"

#include <gui/canvas.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

/* The menu follows documentation/UI-Kit.md: square status chip, five list
 * rows with an icon and a short noun label, one inverted focused row, and the
 * footer action slots. The wide layout is the same model on 128 x 64: two
 * columns of rows, chip across the top, one hint line. */

/* Portrait geometry (64 x 128). */
#define PORTRAIT_W      64
#define PORTRAIT_CHIP_H 15
#define PORTRAIT_ROW_W  60
#define PORTRAIT_ROW_H  14
#define PORTRAIT_ROW_X  2
#define PORTRAIT_ROW_Y  19
#define PORTRAIT_ROW_PITCH 15
#define PORTRAIT_ICON_X 4
#define PORTRAIT_LABEL_X 19
#define PORTRAIT_VALUE_X 60
#define PORTRAIT_FOOTER_RULE_Y 112
#define PORTRAIT_ICON_Y 116
#define PORTRAIT_ICON_CENTER_X 26
#define PORTRAIT_ICON_RIGHT_X 49

/* Wide geometry (128 x 64). */
#define WIDE_W           128
#define WIDE_CHIP_H      15
#define WIDE_ROW_W       62
#define WIDE_ROW_H       14
#define WIDE_COL1_X      2
#define WIDE_COL2_X      64
#define WIDE_ROW_Y       17
#define WIDE_ROW_PITCH   15
#define WIDE_ICON_X      4
#define WIDE_LABEL_X     19
#define WIDE_VALUE_X     60
#define WIDE_HINT_Y      54

typedef struct {
    BleSpamApp* app;
} BleSpamViewModel;

typedef enum {
    IconNone,
    IconOpen,
    IconChange,
    IconPlay,
    IconStop,
    IconBack,
    IconNames,
    IconDevice,
    IconFlood,
    IconInterval,
    IconTarget,
} RowIcon;

/* ---- drawing helpers ---- */

/* 12 px one-bit glyphs on the UI-Kit grid. An icon in a row names the row;
 * an icon in the footer names the action. */
static void draw_row_icon(Canvas* canvas, int32_t x, int32_t y, RowIcon icon) {
    switch(icon) {
    case IconNames:
        /* Three stacked bars: a stream of names. */
        for(int32_t i = 0; i < 3; i++) {
            canvas_draw_box(canvas, x, y + 1 + i * 4, 10, 2);
        }
        break;
    case IconDevice:
        /* Phone with a signal arc: a Bluetooth device. */
        canvas_draw_rframe(canvas, x, y + 1, 7, 10, 2);
        canvas_draw_line(canvas, x + 2, y + 10, x + 4, y + 10);
        canvas_draw_line(canvas, x + 8, y + 2, x + 8, y + 7);
        canvas_draw_line(canvas, x + 10, y + 3, x + 10, y + 6);
        break;
    case IconFlood:
        /* Broadcast: dot with two arcs above. */
        canvas_draw_box(canvas, x + 4, y + 8, 2, 2);
        canvas_draw_line(canvas, x + 1, y + 5, x + 9, y + 5);
        canvas_draw_line(canvas, x + 1, y + 4, x + 1, y + 5);
        canvas_draw_line(canvas, x + 9, y + 4, x + 9, y + 5);
        canvas_draw_line(canvas, x + 3, y + 2, x + 7, y + 2);
        canvas_draw_line(canvas, x + 3, y + 1, x + 3, y + 2);
        canvas_draw_line(canvas, x + 7, y + 1, x + 7, y + 2);
        break;
    case IconInterval:
        /* Clock face with hands. */
        canvas_draw_circle(canvas, x + 5, y + 6, 5);
        canvas_draw_line(canvas, x + 5, y + 6, x + 5, y + 3);
        canvas_draw_line(canvas, x + 5, y + 6, x + 7, y + 7);
        break;
    case IconTarget:
        /* Crosshair. */
        canvas_draw_circle(canvas, x + 5, y + 6, 5);
        canvas_draw_line(canvas, x + 5, y + 0, x + 5, y + 3);
        canvas_draw_line(canvas, x + 5, y + 9, x + 5, y + 12);
        canvas_draw_line(canvas, x + 0, y + 6, x + 3, y + 6);
        canvas_draw_line(canvas, x + 7, y + 6, x + 10, y + 6);
        break;
    default:
        break;
    }
}

/* Footer glyphs, same 12 px grid. */
static void draw_footer_icon(Canvas* canvas, int32_t x, int32_t y, RowIcon icon) {
    switch(icon) {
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

/* Status chip: square corners, filled black while the app is on. */
static void draw_chip(Canvas* canvas, int32_t width, int32_t height, const char* text, bool on) {
    char buf[20];
    if(on) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 0, width, height);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 0, 0, width, height, 2);
    }
    canvas_set_font(canvas, FontSecondary);
    strlcpy(buf, text, sizeof(buf));
    fit_text(canvas, buf, (size_t)(width - 2 * 8));
    canvas_draw_str_aligned(canvas, width / 2, height / 2, AlignCenter, AlignCenter, buf);
    canvas_set_color(canvas, ColorBlack);
}

/* Word-wraps `text` into the portrait content column, left aligned.
 * '\n' starts a new paragraph. Returns the y of the next free baseline. */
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
                canvas_draw_str(canvas, 4, y, line);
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
            fits = !line_len || canvas_string_width(canvas, trial) <= 56;
        }
        if(fits) {
            memcpy(line, trial, line_len + gap + take + 1);
        } else {
            canvas_draw_str(canvas, 4, y, line);
            y += 10;
            memcpy(line, p, take);
            line[take] = '\0';
        }
        p += word_len;
    }
    return y;
}

/* One list row per UI-Kit: 60 x 14, icon at x 4, label at x 19, the value
 * right-aligned when the row has one. The focused row is filled with the
 * icon, label and value inverted. The value is truncated to stay clear of
 * the label; the labels are short nouns by construction. */
static void draw_menu_row(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t row_w,
    bool selected,
    RowIcon icon,
    const char* label,
    const char* value) {
    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_rbox(canvas, x, y, row_w, 14, 4);
        canvas_set_color(canvas, ColorWhite);
    }

    draw_row_icon(canvas, x + 2, y + 1, icon);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + 17, y + 10, label);

    if(value) {
        /* Keep the value inside the row and clear of the label. */
        char buf[12];
        strlcpy(buf, value, sizeof(buf));
        int32_t label_end = x + 17 + (int32_t)canvas_string_width(canvas, label) + 2;
        int32_t value_right = x + row_w - 1;
        int32_t max_value_w = value_right - label_end;
        if(max_value_w > 0) {
            while(strlen(buf) > 1 && canvas_string_width(canvas, buf) > max_value_w) {
                buf[strlen(buf) - 1] = '\0';
            }
            canvas_draw_str_aligned(canvas, value_right, y + 10, AlignRight, AlignBottom, buf);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Current name centred on up to two lines, so the whole name stays readable. */
static void draw_name(Canvas* canvas, int32_t y_top, const char* name) {
    char first[BLE_SPAM_NAME_MAX + 1];
    char second[BLE_SPAM_NAME_MAX + 1];
    canvas_set_font(canvas, FontSecondary);
    if(canvas_string_width(canvas, name) <= 56) {
        canvas_draw_str_aligned(canvas, 32, y_top + 10, AlignCenter, AlignCenter, name);
        return;
    }
    size_t len = strlen(name);
    size_t split = len;
    strlcpy(first, name, sizeof(first));
    while(split > 1 && canvas_string_width(canvas, first) > 56) {
        split--;
        first[split] = '\0';
    }
    strlcpy(second, name + split, sizeof(second));
    fit_text(canvas, second, 56);
    canvas_draw_str_aligned(canvas, 32, y_top + 5, AlignCenter, AlignCenter, first);
    canvas_draw_str_aligned(canvas, 32, y_top + 15, AlignCenter, AlignCenter, second);
}

static void status_chip_text(const BleSpamApp* app, char* chip, size_t size) {
    if(app->active) {
        uint32_t left = ble_spam_app_remaining_s(app);
        snprintf(chip, size, "ON %lu:%02lu", left / 60, left % 60);
    } else if(app->radio_error) {
        strlcpy(chip, "No radio", size);
    } else {
        strlcpy(chip, "OFF", size);
    }
}

/* ---- screens ---- */

static void draw_intro(Canvas* canvas) {
    draw_chip(canvas, 64, 15, "BLE Spam", false);
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(
        canvas,
        28,
        "Floods Bluetooth popups: Apple, Android, Samsung, Windows, and toys.\n\nKeep sessions short.");
    canvas_draw_line(canvas, 4, 112, 59, 112);
    draw_footer_icon(canvas, 26, 116, IconOpen);
    draw_footer_icon(canvas, 49, 116, IconBack);
}

/* The five rows, shared by both orientations. Rows 3 and 4 are steppers and
 * carry their current value on the right. */
static const RowIcon menu_icons[BleSpamModeCount + 2] = {
    IconNames,
    IconDevice,
    IconFlood,
    IconInterval,
    IconTarget,
};

static void draw_menu_portrait(Canvas* canvas, const BleSpamApp* app) {
    char chip[16];
    status_chip_text(app, chip, sizeof(chip));
    draw_chip(canvas, 64, 15, chip, app->active);

    if(app->active) {
        const char* name = (app->active_mode == BleSpamModeHid) ?
                               "Kinetic Test" :
                               ble_spam_names[app->name_idx];
        draw_name(canvas, 18, name);
        canvas_draw_line(canvas, 4, 40, 59, 40);
        canvas_set_font(canvas, FontSecondary);
        draw_wrapped(canvas, 52, "Any key stops.\nAuto-off 3 min.");
        canvas_draw_line(canvas, 4, 112, 59, 112);
        draw_footer_icon(canvas, 26, 116, IconStop);
        draw_footer_icon(canvas, 49, 116, IconBack);
        return;
    }

    const char* interval = ble_spam_interval_label[app->settings.interval_idx];
    const char* target = ble_spam_target_label[app->settings.target_idx];
    const char* values[BleSpamModeCount + 2] = {NULL, NULL, NULL, interval, target};

    for(uint8_t i = 0; i < BleSpamModeCount + 2; i++) {
        draw_menu_row(
            canvas,
            2,
            19 + (int32_t)i * 15,
            60,
            i == app->menu_cursor,
            menu_icons[i],
            ble_spam_row_label[i],
            values[i]);
    }

    RowIcon action = app->menu_cursor >= 3 ? IconChange : IconOpen;
    canvas_draw_line(canvas, 4, 112, 59, 112);
    draw_footer_icon(canvas, 26, 116, action);
    draw_footer_icon(canvas, 49, 116, IconBack);
}

static void draw_menu_wide(Canvas* canvas, const BleSpamApp* app) {
    char chip[16];
    status_chip_text(app, chip, sizeof(chip));
    draw_chip(canvas, 128, 15, chip, app->active);

    if(app->active) {
        const char* name = (app->active_mode == BleSpamModeHid) ?
                               "Kinetic Test" :
                               ble_spam_names[app->name_idx];
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignCenter, name);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, "Any key stops.");
        return;
    }

    const char* interval = ble_spam_interval_label[app->settings.interval_idx];
    const char* target = ble_spam_target_label[app->settings.target_idx];
    const char* values[BleSpamModeCount + 2] = {NULL, NULL, NULL, interval, target};

    /* Five rows in two columns: three on the left, two on the right. The
     * label stays clear of the value; the value sits at the row's right. */
    for(uint8_t i = 0; i < BleSpamModeCount + 2; i++) {
        const bool left_col = i < 3;
        const int32_t col_x = left_col ? WIDE_COL1_X : WIDE_COL2_X;
        const int32_t row = left_col ? (int32_t)i : (int32_t)(i - 3);
        draw_menu_row(
            canvas,
            col_x,
            WIDE_ROW_Y + row * WIDE_ROW_PITCH,
            WIDE_ROW_W,
            i == app->menu_cursor,
            menu_icons[i],
            ble_spam_row_label[i],
            values[i]);
    }

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, WIDE_HINT_Y, AlignCenter, AlignTop, "OK selects. Left/Right changes.");
}

static bool ble_spam_is_wide(const Canvas* canvas) {
    return canvas_width(canvas) > canvas_height(canvas);
}

static void ble_spam_view_draw(Canvas* canvas, void* model) {
    const BleSpamViewModel* view_model = model;
    const BleSpamApp* app = view_model->app;
    canvas_clear(canvas);
    if(ble_spam_is_wide(canvas)) {
        draw_menu_wide(canvas, app);
        return;
    }
    switch(app->screen) {
    case BleSpamScreenIntro:
        draw_intro(canvas);
        break;
    case BleSpamScreenMenu:
    default:
        draw_menu_portrait(canvas, app);
        break;
    }
}

/* ---- input ---- */

static uint8_t step(uint8_t value, uint8_t count, bool forward) {
    return forward ? (uint8_t)((value + 1) % count) : (uint8_t)((value + count - 1) % count);
}

static bool ble_spam_handle_input(BleSpamApp* app, const InputEvent* event, bool* save) {
    const bool press = event->type == InputTypeShort;
    const bool move = press || event->type == InputTypeRepeat;
    BleSpamSettings* settings = &app->settings;

    /* While spinning, the first press of any key stops and is swallowed. */
    if(app->active) {
        if(press) {
            ble_spam_app_stop(app);
            return true;
        }
        return true;
    }

    switch(app->screen) {
    case BleSpamScreenIntro:
        if(press && event->key == InputKeyOk) {
            settings->intro_seen = true;
            app->screen = BleSpamScreenMenu;
            *save = true;
            return true;
        }
        return false;

    case BleSpamScreenMenu:
        if(move && (event->key == InputKeyUp || event->key == InputKeyDown)) {
            app->menu_cursor =
                step(app->menu_cursor, BleSpamModeCount + 2, event->key == InputKeyDown);
            return true;
        }
        if(press && event->key == InputKeyOk) {
            switch(app->menu_cursor) {
            case 0: { /* Spin Names */
                app->name_idx = 0;
                app->counter = 0;
                ble_spam_app_start(app, BleSpamModeNames);
                break;
            }
            case 1: { /* BT Device List */
                app->name_idx = 0;
                app->counter = 0;
                ble_spam_app_start(app, BleSpamModeHid);
                break;
            }
            case 2: { /* Flood Popups */
                app->name_idx = 0;
                app->counter = 0;
                ble_spam_app_start(app, BleSpamModeFlood);
                break;
            }
            case 3: { /* Every (interval) */
                settings->interval_idx =
                    step(settings->interval_idx, BLE_SPAM_INTERVAL_COUNT, true);
                *save = true;
                break;
            }
            case 4: { /* Target */
                settings->target_idx = step(settings->target_idx, BleSpamFloodCount, true);
                *save = true;
                break;
            }
            default:
                break;
            }
            return true;
        }
        return false;

    default:
        return false;
    }
}

static bool ble_spam_view_input(InputEvent* event, void* context) {
    BleSpamApp* app = context;
    bool used = false;
    bool save = false;
    with_view_model(
        app->view,
        BleSpamViewModel* model,
        {
            UNUSED(model);
            used = ble_spam_handle_input(app, event, &save);
        },
        used);
    if(save) view_dispatcher_send_custom_event(app->view_dispatcher, BleSpamEventSave);
    return used;
}

/* ---- lifecycle ---- */

View* ble_spam_view_alloc(BleSpamApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(BleSpamViewModel));
    with_view_model(view, BleSpamViewModel * model, { model->app = app; }, false);
    view_set_context(view, app);
    view_set_adaptive(view, true);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, ble_spam_view_draw);
    view_set_input_callback(view, ble_spam_view_input);
    return view;
}

void ble_spam_view_free(View* view) {
    view_free(view);
}