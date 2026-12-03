#include "bad_usb_view.h"
#include "../helpers/ducky_script.h"
#include <toolbox/path.h>
#include <gui/elements.h>
#include <assets_icons.h>

#define MAX_NAME_LEN 64

struct BadUsb {
    View* view;
    BadUsbButtonCallback callback;
    void* context;
};

typedef struct {
    char file_name[MAX_NAME_LEN];
    char layout[MAX_NAME_LEN];
    BadUsbState state;
    bool pause_wait;
    uint8_t anim_frame;
    BadUsbHidInterface interface;
} BadUsbModel;

#define BAD_USB_MARGIN   4
#define BAD_USB_COLUMN   56
#define BAD_USB_CENTER   32
#define BAD_USB_PILL_H   12
#define BAD_USB_PILL_GAP 1

typedef enum {
    BadUsbPillLeft,
    BadUsbPillCenter,
    BadUsbPillRight,
} BadUsbPill;

// Kinetic pill row: full width, radius 4, key glyph + label in white
static void bad_usb_draw_pill(Canvas* canvas, int32_t y, BadUsbPill pill, const char* label) {
    const int32_t x = 2;
    const int32_t width = 60;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, x, y, width, BAD_USB_PILL_H, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    FuriString* text = furi_string_alloc_set(label);
    elements_string_fit_width(canvas, text, width - 18);
    const int32_t text_y = y + BAD_USB_PILL_H / 2 + 1;
    if(pill == BadUsbPillLeft) {
        canvas_draw_icon(canvas, x + 4, y + 3, &I_ButtonLeft_4x7);
        canvas_draw_str_aligned(
            canvas, x + 12, text_y, AlignLeft, AlignCenter, furi_string_get_cstr(text));
    } else if(pill == BadUsbPillRight) {
        canvas_draw_icon(canvas, x + width - 8, y + 3, &I_ButtonRight_4x7);
        canvas_draw_str_aligned(
            canvas, x + width - 12, text_y, AlignRight, AlignCenter, furi_string_get_cstr(text));
    } else {
        const int32_t text_width = canvas_string_width(canvas, furi_string_get_cstr(text));
        int32_t start = BAD_USB_CENTER - (text_width + 10) / 2;
        if(start < x + 2) start = x + 2;
        canvas_draw_icon(canvas, start, y + 3, &I_ButtonCenter_7x7);
        canvas_draw_str_aligned(
            canvas, start + 10, text_y, AlignLeft, AlignCenter, furi_string_get_cstr(text));
    }
    furi_string_free(text);
    canvas_set_color(canvas, ColorBlack);
}

// Stack up to three pills (left, center, right) from the bottom edge
static void bad_usb_draw_pills(
    Canvas* canvas,
    const char* left,
    const char* center,
    const char* right) {
    const char* labels[3] = {left, center, right};
    const BadUsbPill kinds[3] = {BadUsbPillLeft, BadUsbPillCenter, BadUsbPillRight};
    int32_t count = 0;
    for(size_t i = 0; i < 3; i++) {
        if(labels[i]) count++;
    }
    int32_t y = canvas_height(canvas) - count * (BAD_USB_PILL_H + BAD_USB_PILL_GAP) +
                BAD_USB_PILL_GAP;
    for(size_t i = 0; i < 3; i++) {
        if(!labels[i]) continue;
        bad_usb_draw_pill(canvas, y, kinds[i], labels[i]);
        y += BAD_USB_PILL_H + BAD_USB_PILL_GAP;
    }
}

static void bad_usb_draw_percent(Canvas* canvas, const BadUsbModel* model, bool done) {
    FuriString* text = furi_string_alloc();
    size_t percent = 0;
    if(done) {
        percent = 100;
    } else if(model->state.line_nb > 0 && model->state.line_cur > 0) {
        percent = ((model->state.line_cur - 1) * 100) / model->state.line_nb;
    }
    furi_string_printf(text, "%zu", percent);
    canvas_set_font(canvas, FontBigNumbers);
    const int32_t width = canvas_string_width(canvas, furi_string_get_cstr(text)) + 2 + 10;
    const int32_t x = BAD_USB_CENTER - width / 2;
    canvas_draw_str_aligned(canvas, x, 56, AlignLeft, AlignBottom, furi_string_get_cstr(text));
    canvas_draw_icon(canvas, x + width - 10, 42, &I_Percent_10x14);
    furi_string_free(text);
}

static void bad_usb_draw_status(Canvas* canvas, int32_t y, const char* line1, const char* line2) {
    canvas_set_font(canvas, FontSecondary);
    FuriString* text = furi_string_alloc();
    if(line1) {
        furi_string_set(text, line1);
        elements_string_fit_width(canvas, text, BAD_USB_COLUMN);
        canvas_draw_str_aligned(
            canvas, BAD_USB_CENTER, y, AlignCenter, AlignTop, furi_string_get_cstr(text));
    }
    if(line2) {
        furi_string_set(text, line2);
        elements_string_fit_width(canvas, text, BAD_USB_COLUMN);
        canvas_draw_str_aligned(
            canvas, BAD_USB_CENTER, y + 10, AlignCenter, AlignTop, furi_string_get_cstr(text));
    }
    furi_string_free(text);
}

static void bad_usb_draw_callback(Canvas* canvas, void* _model) {
    BadUsbModel* model = _model;
    const bool ble = model->interface == BadUsbHidInterfaceBle;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Heading: left-aligned title and rule
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, BAD_USB_MARGIN, 12, AlignLeft, AlignBottom, "Bad USB");
    canvas_draw_line(canvas, BAD_USB_MARGIN, 15, BAD_USB_MARGIN + BAD_USB_COLUMN - 1, 15);

    // Script name, then interface and keyboard layout
    FuriString* disp_str = furi_string_alloc_set(model->file_name);
    canvas_set_font(canvas, FontSecondary);
    elements_string_fit_width(canvas, disp_str, BAD_USB_COLUMN);
    canvas_draw_str_aligned(
        canvas, BAD_USB_MARGIN, 19, AlignLeft, AlignTop, furi_string_get_cstr(disp_str));
    furi_string_printf(
        disp_str,
        "%s - %s",
        ble ? "BLE" : "USB",
        strlen(model->layout) ? model->layout : "default");
    elements_string_fit_width(canvas, disp_str, BAD_USB_COLUMN);
    canvas_draw_str_aligned(
        canvas, BAD_USB_MARGIN, 29, AlignLeft, AlignTop, furi_string_get_cstr(disp_str));

    BadUsbWorkerState state = model->state.state;

    if(state == BadUsbStateNotConnected) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, BAD_USB_CENTER, 46, AlignCenter, AlignTop, "Connect");
        bad_usb_draw_status(canvas, 59, "to a computer", NULL);
    } else if(state == BadUsbStateWillRun) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, BAD_USB_CENTER, 46, AlignCenter, AlignTop, "Armed");
        bad_usb_draw_status(canvas, 59, "Runs when", "connected");
    } else if(state == BadUsbStateFileError) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, BAD_USB_CENTER, 46, AlignCenter, AlignTop, "File error");
        bad_usb_draw_status(canvas, 59, "Can't open", "this script");
    } else if(state == BadUsbStateScriptError) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, BAD_USB_CENTER, 42, AlignCenter, AlignTop, "Script error");
        furi_string_printf(disp_str, "Line %zu", model->state.error_line);
        bad_usb_draw_status(
            canvas, 55, furi_string_get_cstr(disp_str), model->state.error);
    } else if(state == BadUsbStateIdle) {
        bad_usb_draw_percent(canvas, model, false);
        bad_usb_draw_status(canvas, 61, "Ready", NULL);
    } else if(state == BadUsbStateRunning) {
        bad_usb_draw_percent(canvas, model, false);
        bad_usb_draw_status(canvas, 61, "Running", NULL);
    } else if(state == BadUsbStateDone) {
        bad_usb_draw_percent(canvas, model, true);
        bad_usb_draw_status(canvas, 61, "Done", NULL);
    } else if(state == BadUsbStateDelay) {
        bad_usb_draw_percent(canvas, model, false);
        furi_string_printf(disp_str, "Wait %lus", model->state.delay_remain);
        bad_usb_draw_status(canvas, 61, furi_string_get_cstr(disp_str), NULL);
    } else if(state == BadUsbStatePaused) {
        bad_usb_draw_percent(canvas, model, false);
        bad_usb_draw_status(canvas, 61, "Paused", NULL);
    } else if(state == BadUsbStateWaitForBtn) {
        bad_usb_draw_percent(canvas, model, false);
        bad_usb_draw_status(canvas, 61, "Waiting for", "your OK");
    } else {
        bad_usb_draw_status(canvas, 50, "Loading...", NULL);
    }

    furi_string_free(disp_str);

    // Pill rows stack from the bottom, same keys as before
    if((state == BadUsbStateIdle) || (state == BadUsbStateDone) ||
       (state == BadUsbStateNotConnected)) {
        bad_usb_draw_pills(canvas, ble ? "Config" : "Layout", "Run", ble ? "USB" : "BLE");
    } else if((state == BadUsbStateRunning) || (state == BadUsbStateDelay)) {
        bad_usb_draw_pills(canvas, NULL, "Stop", model->pause_wait ? NULL : "Pause");
    } else if(state == BadUsbStatePaused) {
        bad_usb_draw_pills(canvas, NULL, "End", "Resume");
    } else if(state == BadUsbStateWaitForBtn) {
        bad_usb_draw_pills(canvas, NULL, "Continue", NULL);
    } else if(state == BadUsbStateWillRun) {
        bad_usb_draw_pills(canvas, NULL, "Cancel", NULL);
    }
}

static bool bad_usb_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    BadUsb* bad_usb = context;
    bool consumed = false;

    if(event->type == InputTypeShort) {
        if(event->key == InputKeyLeft) {
            consumed = true;
            furi_assert(bad_usb->callback);
            bad_usb->callback(event->key, bad_usb->context);
        } else if(event->key == InputKeyOk) {
            with_view_model(
                bad_usb->view, BadUsbModel * model, { model->pause_wait = false; }, true);
            consumed = true;
            furi_assert(bad_usb->callback);
            bad_usb->callback(event->key, bad_usb->context);
        } else if(event->key == InputKeyRight) {
            with_view_model(
                bad_usb->view,
                BadUsbModel * model,
                {
                    if((model->state.state == BadUsbStateRunning) ||
                       (model->state.state == BadUsbStateDelay)) {
                        model->pause_wait = true;
                    }
                },
                true);
            consumed = true;
            furi_assert(bad_usb->callback);
            bad_usb->callback(event->key, bad_usb->context);
        }
    }

    return consumed;
}

BadUsb* bad_usb_view_alloc(void) {
    BadUsb* bad_usb = malloc(sizeof(BadUsb));

    bad_usb->view = view_alloc();
    view_allocate_model(bad_usb->view, ViewModelTypeLocking, sizeof(BadUsbModel));
    view_set_context(bad_usb->view, bad_usb);
    view_set_orientation(bad_usb->view, ViewOrientationVertical);
    view_set_draw_callback(bad_usb->view, bad_usb_draw_callback);
    view_set_input_callback(bad_usb->view, bad_usb_input_callback);

    return bad_usb;
}

void bad_usb_view_free(BadUsb* bad_usb) {
    furi_assert(bad_usb);
    view_free(bad_usb->view);
    free(bad_usb);
}

View* bad_usb_view_get_view(BadUsb* bad_usb) {
    furi_assert(bad_usb);
    return bad_usb->view;
}

void bad_usb_view_set_button_callback(
    BadUsb* bad_usb,
    BadUsbButtonCallback callback,
    void* context) {
    furi_assert(bad_usb);
    furi_assert(callback);
    with_view_model(
        bad_usb->view,
        BadUsbModel * model,
        {
            UNUSED(model);
            bad_usb->callback = callback;
            bad_usb->context = context;
        },
        true);
}

void bad_usb_view_set_file_name(BadUsb* bad_usb, const char* name) {
    furi_assert(name);
    with_view_model(
        bad_usb->view,
        BadUsbModel * model,
        { strlcpy(model->file_name, name, MAX_NAME_LEN); },
        true);
}

void bad_usb_view_set_layout(BadUsb* bad_usb, const char* layout) {
    furi_assert(layout);
    with_view_model(
        bad_usb->view,
        BadUsbModel * model,
        { strlcpy(model->layout, layout, MAX_NAME_LEN); },
        true);
}

void bad_usb_view_set_state(BadUsb* bad_usb, BadUsbState* st) {
    furi_assert(st);
    with_view_model(
        bad_usb->view,
        BadUsbModel * model,
        {
            memcpy(&(model->state), st, sizeof(BadUsbState));
            model->anim_frame ^= 1;
            if(model->state.state == BadUsbStatePaused) {
                model->pause_wait = false;
            }
        },
        true);
}

void bad_usb_view_set_interface(BadUsb* bad_usb, BadUsbHidInterface interface) {
    with_view_model(bad_usb->view, BadUsbModel * model, { model->interface = interface; }, true);
}

bool bad_usb_view_is_idle_state(BadUsb* bad_usb) {
    bool is_idle = false;
    with_view_model(
        bad_usb->view,
        BadUsbModel * model,
        {
            if((model->state.state == BadUsbStateIdle) ||
               (model->state.state == BadUsbStateDone) ||
               (model->state.state == BadUsbStateNotConnected)) {
                is_idle = true;
            }
        },
        false);
    return is_idle;
}
