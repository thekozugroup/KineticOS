#include "ble_spam.h"

#include <gui/canvas.h>
#include <input/input.h>
#include <stdio.h>
#include <string.h>

/* 64 x 128 portrait layout.
 *   0..14    status chip (full width, 15 px tall)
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
    BleSpamApp* app;
} BleSpamViewModel;

typedef enum {
    IconNone,
    IconOpen,
    IconChange,
    IconPlay,
    IconStop,
    IconBack,
} FooterIcon;

/* ---- drawing helpers ---- */

static void draw_icon(Canvas* canvas, int32_t x, int32_t y, FooterIcon icon) {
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

static void draw_row(
    Canvas* canvas,
    int32_t y,
    bool selected,
    const char* label,
    const char* value) {
    char buf[24];
    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        canvas_draw_box(canvas, 1, y, SCREEN_W - 2, ROW_H - 1);
        canvas_set_color(canvas, ColorWhite);
    }
    size_t value_w = value ? canvas_string_width(canvas, value) : 0;
    strlcpy(buf, label, sizeof(buf));
    fit_text(canvas, buf, (size_t)(SCREEN_W - 2 * MARGIN) - (value_w ? value_w + 3 : 0));
    canvas_draw_str(canvas, MARGIN, y + 9, buf);
    if(value) {
        canvas_draw_str_aligned(canvas, SCREEN_W - MARGIN, y + 9, AlignRight, AlignBottom, value);
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Current name centred on up to two lines, so the whole name stays readable. */
static void draw_name(Canvas* canvas, int32_t y_top, const char* name) {
    char first[BLE_SPAM_NAME_MAX + 1];
    char second[BLE_SPAM_NAME_MAX + 1];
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

/* ---- screens ---- */

static void draw_intro(Canvas* canvas) {
    draw_chip(canvas, "BLE Spam");
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(
        canvas,
        28,
        "Floods Bluetooth popups: Apple, Android, Samsung, Windows, and toys.\n\nKeep sessions short.");
    draw_footer(canvas, IconOpen);
}

static void draw_menu(Canvas* canvas, const BleSpamApp* app) {
    char chip[16];

    if(app->active) {
        uint32_t left = ble_spam_app_remaining_s(app);
        snprintf(chip, sizeof(chip), "ON %lu:%02lu", left / 60, left % 60);
    } else if(app->radio_error) {
        strlcpy(chip, "No radio", sizeof(chip));
    } else {
        strlcpy(chip, "OFF", sizeof(chip));
    }
    draw_chip(canvas, chip);

    if(app->active) {
        const char* name = (app->active_mode == BleSpamModeHid) ?
                               "Kinetic Test" :
                               ble_spam_names[app->name_idx];
        draw_name(canvas, 18, name);
        canvas_draw_line(canvas, MARGIN, 40, SCREEN_W - MARGIN - 1, 40);
        canvas_set_font(canvas, FontSecondary);
        draw_wrapped(canvas, 52, "Any key stops.\nAuto-off 3 min.");
        draw_footer(canvas, IconStop);
        return;
    }

    canvas_set_font(canvas, FontSecondary);
    const char* labels[5] = {
        ble_spam_mode_label[BleSpamModeNames],
        ble_spam_mode_label[BleSpamModeHid],
        ble_spam_mode_label[BleSpamModeFlood],
        "Every",
        "Target",
    };
    const char* interval = ble_spam_interval_label[app->settings.interval_idx];
    const char* target = ble_spam_target_label[app->settings.target_idx];
    const char* values[5] = {NULL, NULL, NULL, interval, target};
    for(uint8_t i = 0; i < 5; i++) {
        draw_row(canvas, 22 + ROW_H * i, i == app->menu_cursor, labels[i], values[i]);
    }

    FooterIcon icon = IconOpen;
    if(app->menu_cursor == 3 || app->menu_cursor == 4) icon = IconChange;
    draw_footer(canvas, icon);
}

static void ble_spam_view_draw(Canvas* canvas, void* model) {
    const BleSpamViewModel* view_model = model;
    const BleSpamApp* app = view_model->app;
    canvas_clear(canvas);
    switch(app->screen) {
    case BleSpamScreenIntro:
        draw_intro(canvas);
        break;
    case BleSpamScreenMenu:
    default:
        draw_menu(canvas, app);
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
            app->menu_cursor = step(app->menu_cursor, 5, event->key == InputKeyDown);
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
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, ble_spam_view_draw);
    view_set_input_callback(view, ble_spam_view_input);
    return view;
}

void ble_spam_view_free(View* view) {
    view_free(view);
}
