#include <gui/canvas.h>
#include <furi.h>
#include <gui/view.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <stdint.h>

#include "desktop_view_pin_input.h"

#define NO_ACTIVITY_TIMEOUT 15000

// KineticOS portrait kit: 64x128 canvas, PIN cells wrap into rows of 5
#define PIN_CELL_SIZE    10
#define PIN_CELL_PITCH   11
#define PIN_CELLS_PER_ROW 5
#define DEFAULT_PIN_X    32
#define DEFAULT_PIN_Y    44

#define MIN_PIN_LENGTH DESKTOP_PIN_CODE_MIN_LEN
#define MAX_PIN_LENGTH DESKTOP_PIN_CODE_MAX_LEN

struct DesktopViewPinInput {
    View* view;
    DesktopViewPinInputCallback back_callback;
    DesktopViewPinInputCallback timeout_callback;
    DesktopViewPinInputDoneCallback done_callback;
    void* context;
    FuriTimer* timer;
};

typedef struct {
    DesktopPinCode pin;
    bool pin_hidden;
    bool locked_input;
    uint8_t pin_x;
    uint8_t pin_y;
    const char* primary_str;
    uint8_t primary_str_x;
    uint8_t primary_str_y;
    const char* secondary_str;
    uint8_t secondary_str_x;
    uint8_t secondary_str_y;
    const char* tertiary_str;
    uint8_t tertiary_str_x;
    uint8_t tertiary_str_y;
    const char* button_label;
} DesktopViewPinInputModel;

static bool desktop_view_pin_input_input(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    DesktopViewPinInput* pin_input = context;
    DesktopViewPinInputModel* model = view_get_model(pin_input->view);

    bool call_back_callback = false;
    bool call_done_callback = false;
    DesktopPinCode pin_code = {0};

    if(event->type == InputTypeShort) {
        switch(event->key) {
        case InputKeyRight:
        case InputKeyLeft:
        case InputKeyDown:
        case InputKeyUp:
            if(!model->locked_input) {
                if(model->pin.length < MAX_PIN_LENGTH) {
                    model->pin.data[model->pin.length++] = event->key;
                }
            }
            break;
        case InputKeyOk:
            if(model->pin.length >= MIN_PIN_LENGTH) {
                call_done_callback = true;
                pin_code = model->pin;
            }
            break;
        case InputKeyBack:
            if(!model->locked_input) {
                if(model->pin.length > 0) {
                    model->pin.length = 0;
                } else {
                    call_back_callback = true;
                }
            }
            break;
        default:
            furi_crash();
            break;
        }
    }
    view_commit_model(pin_input->view, true);

    if(call_done_callback && pin_input->done_callback) {
        pin_input->done_callback(&pin_code, pin_input->context);
    } else if(call_back_callback && pin_input->back_callback) {
        pin_input->back_callback(pin_input->context);
    }

    furi_timer_start(pin_input->timer, NO_ACTIVITY_TIMEOUT);

    return true;
}

static void desktop_view_pin_input_draw_cells(Canvas* canvas, DesktopViewPinInputModel* model) {
    furi_assert(canvas);
    furi_assert(model);

    uint8_t draw_pin_size = MAX(MIN_PIN_LENGTH, model->pin.length + 1);
    if(model->locked_input || (model->pin.length == MAX_PIN_LENGTH)) {
        draw_pin_size = model->pin.length;
    }

    const uint8_t rows = (draw_pin_size + PIN_CELLS_PER_ROW - 1) / PIN_CELLS_PER_ROW;
    const int32_t grid_h = rows * PIN_CELL_SIZE + (rows - 1) * 4;
    int32_t origin_y = (int32_t)model->pin_y - grid_h / 2;

    for(int i = 0; i < draw_pin_size; ++i) {
        const int32_t row = i / PIN_CELLS_PER_ROW;
        const int32_t col = i % PIN_CELLS_PER_ROW;
        const int32_t in_row = MIN((int32_t)draw_pin_size - row * PIN_CELLS_PER_ROW,
                                   PIN_CELLS_PER_ROW);
        const int32_t row_w = in_row * PIN_CELL_SIZE + (in_row - 1) * (PIN_CELL_PITCH - PIN_CELL_SIZE);
        const int32_t x = (int32_t)model->pin_x - row_w / 2 + col * PIN_CELL_PITCH;
        const int32_t y = origin_y + row * (PIN_CELL_SIZE + 4);

        canvas_draw_frame(canvas, x, y, PIN_CELL_SIZE, PIN_CELL_SIZE);
        if(i < model->pin.length) {
            if(model->pin_hidden) {
                canvas_draw_dot(canvas, x + 5, y + 5);
                canvas_draw_dot(canvas, x + 4, y + 5);
                canvas_draw_dot(canvas, x + 6, y + 5);
                canvas_draw_dot(canvas, x + 5, y + 4);
                canvas_draw_dot(canvas, x + 5, y + 6);
            } else {
                const int32_t ax = x + (PIN_CELL_SIZE - 7) / 2;
                const int32_t ay = y + (PIN_CELL_SIZE - 9) / 2;
                switch(model->pin.data[i]) {
                case InputKeyDown:
                    canvas_draw_icon_ex(
                        canvas, ax, ay, &I_Pin_arrow_up_7x9, IconRotation180);
                    break;
                case InputKeyUp:
                    canvas_draw_icon_ex(canvas, ax, ay, &I_Pin_arrow_up_7x9, IconRotation0);
                    break;
                case InputKeyLeft:
                    canvas_draw_icon_ex(
                        canvas, x + (PIN_CELL_SIZE - 7) / 2, ay - 1, &I_Pin_arrow_up_7x9,
                        IconRotation270);
                    break;
                case InputKeyRight:
                    canvas_draw_icon_ex(
                        canvas, x + (PIN_CELL_SIZE - 7) / 2, ay - 1, &I_Pin_arrow_up_7x9,
                        IconRotation90);
                    break;
                default:
                    furi_crash();
                    break;
                }
            }
        } else if(i == model->pin.length) {
            canvas_draw_icon(canvas, x + 3, y + PIN_CELL_SIZE + 1, &I_Pin_pointer_5x3);
        }
    }
}

static void desktop_view_pin_input_draw(Canvas* canvas, void* context) {
    furi_assert(canvas);
    furi_assert(context);

    canvas_set_font(canvas, FontSecondary);
    DesktopViewPinInputModel* model = context;

    // KineticOS portrait kit: title from secondary label, rule, PIN grid, pill button
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, model->secondary_str ? model->secondary_str : "Unlock");
    canvas_draw_line(canvas, 4, 15, 59, 15);
    canvas_set_font(canvas, FontSecondary);

    desktop_view_pin_input_draw_cells(canvas, model);

    if(model->tertiary_str) {
        canvas_draw_str_aligned(
            canvas, 32, 78, AlignCenter, AlignCenter, model->tertiary_str);
    } else if(!model->locked_input && model->pin.length == 0) {
        canvas_draw_str_aligned(canvas, 32, 76, AlignCenter, AlignCenter, "Up Down Left Right");
        canvas_draw_str_aligned(canvas, 32, 86, AlignCenter, AlignCenter, "enter your PIN");
    }

    if(!model->locked_input && model->pin.length > 0) {
        canvas_draw_str_aligned(canvas, 32, 86, AlignCenter, AlignCenter, "Back = clear");
    }

    if(model->button_label && ((model->pin.length >= MIN_PIN_LENGTH) || model->locked_input)) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, 3, 104, 58, 15, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 32, 111, AlignCenter, AlignCenter, model->button_label);
        canvas_set_color(canvas, ColorBlack);
    }
}

void desktop_view_pin_input_timer_callback(void* context) {
    DesktopViewPinInput* pin_input = context;

    if(pin_input->timeout_callback) {
        pin_input->timeout_callback(pin_input->context);
    }
}

static void desktop_view_pin_input_enter(void* context) {
    DesktopViewPinInput* pin_input = context;
    furi_timer_start(pin_input->timer, NO_ACTIVITY_TIMEOUT);
}

static void desktop_view_pin_input_exit(void* context) {
    DesktopViewPinInput* pin_input = context;
    furi_timer_stop(pin_input->timer);
}

DesktopViewPinInput* desktop_view_pin_input_alloc(void) {
    DesktopViewPinInput* pin_input = malloc(sizeof(DesktopViewPinInput));
    pin_input->view = view_alloc();
    view_allocate_model(pin_input->view, ViewModelTypeLocking, sizeof(DesktopViewPinInputModel));
    view_set_context(pin_input->view, pin_input);
    view_set_orientation(pin_input->view, ViewOrientationVertical);
    view_set_draw_callback(pin_input->view, desktop_view_pin_input_draw);
    view_set_input_callback(pin_input->view, desktop_view_pin_input_input);
    pin_input->timer =
        furi_timer_alloc(desktop_view_pin_input_timer_callback, FuriTimerTypeOnce, pin_input);
    view_set_enter_callback(pin_input->view, desktop_view_pin_input_enter);
    view_set_exit_callback(pin_input->view, desktop_view_pin_input_exit);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->pin_x = DEFAULT_PIN_X;
    model->pin_y = DEFAULT_PIN_Y;
    model->pin.length = 0;
    view_commit_model(pin_input->view, false);

    return pin_input;
}

void desktop_view_pin_input_free(DesktopViewPinInput* pin_input) {
    furi_assert(pin_input);

    furi_timer_free(pin_input->timer);

    view_free(pin_input->view);
    free(pin_input);
}

void desktop_view_pin_input_lock_input(DesktopViewPinInput* pin_input) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->locked_input = true;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_unlock_input(DesktopViewPinInput* pin_input) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->locked_input = false;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_pin(DesktopViewPinInput* pin_input, const DesktopPinCode* pin) {
    furi_assert(pin_input);
    furi_assert(pin);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->pin = *pin;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_reset_pin(DesktopViewPinInput* pin_input) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->pin.length = 0;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_hide_pin(DesktopViewPinInput* pin_input, bool pin_hidden) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->pin_hidden = pin_hidden;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_label_button(DesktopViewPinInput* pin_input, const char* label) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->button_label = label;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_label_primary(
    DesktopViewPinInput* pin_input,
    uint8_t x,
    uint8_t y,
    const char* label) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->primary_str = label;
    model->primary_str_x = x;
    model->primary_str_y = y;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_label_secondary(
    DesktopViewPinInput* pin_input,
    uint8_t x,
    uint8_t y,
    const char* label) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->secondary_str = label;
    model->secondary_str_x = x;
    model->secondary_str_y = y;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_label_tertiary(
    DesktopViewPinInput* pin_input,
    uint8_t x,
    uint8_t y,
    const char* label) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->tertiary_str = label;
    model->tertiary_str_x = x;
    model->tertiary_str_y = y;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_pin_position(DesktopViewPinInput* pin_input, uint8_t x, uint8_t y) {
    furi_assert(pin_input);

    DesktopViewPinInputModel* model = view_get_model(pin_input->view);
    model->pin_x = x;
    model->pin_y = y;
    view_commit_model(pin_input->view, true);
}

void desktop_view_pin_input_set_context(DesktopViewPinInput* pin_input, void* context) {
    furi_assert(pin_input);
    pin_input->context = context;
}

void desktop_view_pin_input_set_timeout_callback(
    DesktopViewPinInput* pin_input,
    DesktopViewPinInputCallback callback) {
    furi_assert(pin_input);
    pin_input->timeout_callback = callback;
}

void desktop_view_pin_input_set_back_callback(
    DesktopViewPinInput* pin_input,
    DesktopViewPinInputCallback callback) {
    furi_assert(pin_input);
    pin_input->back_callback = callback;
}

void desktop_view_pin_input_set_done_callback(
    DesktopViewPinInput* pin_input,
    DesktopViewPinInputDoneCallback callback) {
    furi_assert(pin_input);
    pin_input->done_callback = callback;
}

View* desktop_view_pin_input_get_view(DesktopViewPinInput* pin_input) {
    furi_assert(pin_input);
    return pin_input->view;
}
