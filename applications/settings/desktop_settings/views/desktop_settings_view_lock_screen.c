#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/elements.h>
#include <locale/locale.h>
#include <assets_icons.h>
#include <string.h>

#include "desktop_settings_view_lock_screen.h"

// Lock screen editor: a live preview on the left half of the canvas and the
// style list on the right, with key hints underneath. Up/Down pick a style,
// OK edits the custom message, Hold OK resets both to the defaults.

#define LOCK_PREVIEW_W (30)
#define LOCK_LIST_X    (36)
#define LOCK_LIST_Y    (19)
#define LOCK_ROW_PITCH (10)
#define LOCK_HINT_Y    (100)

static const char* const lock_style_names[DesktopLockStyleNumber] = {
    "Clock",
    "Minimal",
    "Card",
    "Dots",
};

struct DesktopSettingsViewLockScreen {
    View* view;
    DesktopSettingsViewLockScreenMessageCallback message_callback;
    void* message_context;
};

typedef struct {
    DesktopSettings* settings;
    size_t selected;
} DesktopSettingsViewLockScreenModel;

static void lock_screen_draw_clock(Canvas* canvas, int32_t x, int32_t y) {
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);
    char time[8];
    if(locale_get_time_format() == LocaleTimeFormat12h) {
        uint8_t hour = datetime.hour % 12;
        snprintf(time, sizeof(time), "%u:%02u", hour ? hour : 12, datetime.minute);
    } else {
        snprintf(time, sizeof(time), "%02u:%02u", datetime.hour, datetime.minute);
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, x, y, AlignCenter, AlignTop, time);
}

static void lock_screen_draw_preview(Canvas* canvas, const DesktopSettings* settings) {
    const DesktopLockStyle style = settings->lock_style;
    canvas_draw_rframe(canvas, 1, LOCK_LIST_Y - 1, LOCK_PREVIEW_W, 80, 4);

    if(style == DesktopLockStyleDots) {
        for(int32_t y = LOCK_LIST_Y + 3; y < LOCK_LIST_Y + 76; y += 4) {
            for(int32_t x = 4; x < LOCK_PREVIEW_W; x += 4) {
                canvas_draw_dot(canvas, x, y);
            }
        }
    } else if(style == DesktopLockStyleCard) {
        canvas_draw_rframe(canvas, 4, LOCK_LIST_Y + 6, LOCK_PREVIEW_W - 6, 46, 3);
    }

    lock_screen_draw_clock(canvas, LOCK_PREVIEW_W / 2, LOCK_LIST_Y + 26);

    if(style == DesktopLockStyleClock) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 3, LOCK_LIST_Y + 52, AlignLeft, AlignTop, "Kinetic");
    } else if(style == DesktopLockStyleCard) {
        canvas_set_font(canvas, FontSecondary);
        FuriString* text = furi_string_alloc();
        if(settings->lock_message[0]) {
            // Two short lines only; the real lock screen shows the full text
            furi_string_set(text, settings->lock_message);
            if(furi_string_size(text) > 18) {
                furi_string_left(text, 18);
                furi_string_push_back(text, '.');
                furi_string_push_back(text, '.');
                furi_string_push_back(text, '.');
            }
            elements_multiline_text_aligned(
                canvas, LOCK_PREVIEW_W / 2, LOCK_LIST_Y + 30, AlignCenter, AlignTop,
                furi_string_get_cstr(text));
        } else {
            canvas_draw_str_aligned(
                canvas, LOCK_PREVIEW_W / 2, LOCK_LIST_Y + 40, AlignCenter, AlignTop, "msg");
        }
        furi_string_free(text);
    }
}

static void lock_screen_draw(Canvas* canvas, void* context) {
    const DesktopSettingsViewLockScreenModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Lock Screen");
    canvas_draw_line(canvas, 4, 15, 59, 15);
    if(!model->settings) return;

    const DesktopSettings* settings = model->settings;

    lock_screen_draw_preview(canvas, settings);

    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < DesktopLockStyleNumber; i++) {
        const int32_t y = LOCK_LIST_Y + (int32_t)i * LOCK_ROW_PITCH;
        if(i == model->selected) {
            canvas_draw_rbox(canvas, LOCK_LIST_X - 2, y - 1, 30, LOCK_ROW_PITCH, 3);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, LOCK_LIST_X, y + 7, lock_style_names[i]);
        canvas_set_color(canvas, ColorBlack);
    }

    // Message row under the styles
    const int32_t msg_y = LOCK_LIST_Y + (int32_t)DesktopLockStyleNumber * LOCK_ROW_PITCH + 8;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    FuriString* msg = furi_string_alloc_set(settings->lock_message[0] ? settings->lock_message
                                                                      : "None");
    elements_string_fit_width(canvas, msg, 26);
    canvas_draw_str(canvas, LOCK_LIST_X, msg_y + 7, furi_string_get_cstr(msg));
    furi_string_free(msg);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, LOCK_LIST_X - 2, msg_y - 9, AlignLeft, AlignTop, "Message:");

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 4, LOCK_HINT_Y - 3, 59, LOCK_HINT_Y - 3);
    canvas_draw_icon(canvas, 4, LOCK_HINT_Y, &I_ButtonCenter_7x7);
    canvas_draw_str(canvas, 14, LOCK_HINT_Y + 7, "Edit message");
    canvas_draw_str(canvas, 4, LOCK_HINT_Y + 16, "< > Move");
    canvas_draw_str(canvas, 4, LOCK_HINT_Y + 25, "Hold OK: reset");
}

static bool lock_screen_input(InputEvent* event, void* context) {
    DesktopSettingsViewLockScreen* instance = context;
    if(event->key == InputKeyBack) return false;

    const bool short_press = event->type == InputTypeShort;
    const bool repeat = event->type == InputTypeRepeat;
    const bool long_press = event->type == InputTypeLong;
    if(!short_press && !repeat && !long_press) return true;

    bool update = false;
    bool edit_message = false;
    DesktopSettingsViewLockScreenModel* model = view_get_model(instance->view);
    DesktopSettings* settings = model->settings;

    if(settings) {
        if((event->key == InputKeyUp || event->key == InputKeyDown) && (short_press || repeat)) {
            const size_t step = event->key == InputKeyUp ? DesktopLockStyleNumber - 1 : 1;
            model->selected = (model->selected + step) % DesktopLockStyleNumber;
            settings->lock_style = (uint8_t)model->selected;
            update = true;
        } else if(event->key == InputKeyOk && short_press) {
            edit_message = true;
        } else if(event->key == InputKeyOk && long_press) {
            desktop_settings_reset_lock(settings);
            model->selected = settings->lock_style;
            update = true;
        }
    }

    view_commit_model(instance->view, update);
    if(edit_message && instance->message_callback) {
        instance->message_callback(instance->message_context);
    }
    return true;
}

DesktopSettingsViewLockScreen* desktop_settings_view_lock_screen_alloc(void) {
    DesktopSettingsViewLockScreen* instance = malloc(sizeof(DesktopSettingsViewLockScreen));
    instance->view = view_alloc();
    view_set_context(instance->view, instance);
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(
        instance->view, ViewModelTypeLocking, sizeof(DesktopSettingsViewLockScreenModel));
    view_set_draw_callback(instance->view, lock_screen_draw);
    view_set_input_callback(instance->view, lock_screen_input);
    return instance;
}

void desktop_settings_view_lock_screen_free(DesktopSettingsViewLockScreen* instance) {
    furi_assert(instance);
    view_free(instance->view);
    free(instance);
}

View* desktop_settings_view_lock_screen_get_view(DesktopSettingsViewLockScreen* instance) {
    furi_assert(instance);
    return instance->view;
}

void desktop_settings_view_lock_screen_set_settings(
    DesktopSettingsViewLockScreen* instance,
    DesktopSettings* settings,
    DesktopSettingsViewLockScreenMessageCallback message_callback,
    void* message_context) {
    furi_assert(instance);

    instance->message_callback = settings ? message_callback : NULL;
    instance->message_context = settings ? message_context : NULL;
    with_view_model(
        instance->view,
        DesktopSettingsViewLockScreenModel * model,
        {
            model->settings = settings;
            if(settings) {
                model->selected =
                    MIN((size_t)settings->lock_style, (size_t)(DesktopLockStyleNumber - 1));
            }
        },
        true);
}
