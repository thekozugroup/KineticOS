#include "text_input.h"
#include <gui/elements.h>
#include <furi.h>

/*
 * KineticOS portrait T9 text input (64 x 128, ViewOrientationVertical).
 *
 * Layout:
 *   y   0..13   Header (FontSecondary) + 1 px rule
 *   y  15..29   Text box (rounded frame)
 *   y  33..94   3 x 4 multi-tap keypad (19 x 14 keys)
 *   y  99..112  Save pill
 *   y 116..126  Status strip: mode chip + hint, or live multi-tap preview
 *
 * Public API and model ownership are unchanged from stock text_input.
 */

struct TextInput {
    View* view;
    FuriTimer* timer; /**< Validator error popup timeout */
    FuriTimer* tap_timer; /**< Multi-tap commit timeout */
};

typedef enum {
    TextInputModeAbc, /**< Smart auto-capitalization */
    TextInputModeLower,
    TextInputModeUpper,
    TextInputModeDigits,
    TextInputModeCount,
} TextInputMode;

typedef struct {
    const char* header;
    char* text_buffer;
    size_t text_buffer_size;
    size_t minimum_length;
    bool clear_default_text;

    TextInputCallback callback;
    void* callback_context;

    uint8_t selected_row;
    uint8_t selected_column;

    TextInputMode mode;

    bool pending_active; /**< Last char in buffer is still cycling */
    uint8_t pending_key; /**< Digit (0..9) of the cycling key */
    uint8_t pending_index; /**< Index into the key's candidate list */
    bool pending_upper; /**< Case chosen when the cycle started */
    uint32_t pending_deadline; /**< Tick when the cycle commits */

    TextInputValidatorCallback validator_callback;
    void* validator_callback_context;
    FuriString* validator_text;
    bool validator_message_visible;
} TextInputModel;

#define TEXT_INPUT_TAP_TIMEOUT_MS 700U

#define KEYPAD_COLUMNS 3U
#define KEYPAD_ROWS    4U
#define SAVE_ROW       4U /* Row index of the Save pill */

#define KEY_WIDTH   19
#define KEY_HEIGHT  14
#define KEY_PITCH_X 20
#define KEY_PITCH_Y 16
#define KEYPAD_X    2
#define KEYPAD_Y    33

#define TEXT_BOX_X        2
#define TEXT_BOX_Y        15
#define TEXT_BOX_W        60
#define TEXT_BOX_H        15
#define TEXT_LEFT         5
#define TEXT_BASELINE     25
#define TEXT_AVAIL_WIDTH  52
#define TEXT_ELLIPSIS_GAP 2

#define SAVE_X 2
#define SAVE_Y 99
#define SAVE_W 60
#define SAVE_H 14

#define STRIP_Y        116
#define STRIP_H        11
#define STRIP_BASELINE 125

#define HEADER_MAX_WIDTH 60

typedef enum {
    KeyTypeDigit,
    KeyTypeMode,
    KeyTypeDelete,
    KeyTypeSave,
} KeyType;

typedef struct {
    const char* chars; /**< Multi-tap candidates, lowercase */
    const char* label; /**< Lowercase key label */
} T9Key;

/* Indexed by the key's digit */
static const T9Key t9_keys[10] = {
    {" 0_", "0 _"},
    {"_-.1", "1-_"},
    {"abc2", "abc"},
    {"def3", "def"},
    {"ghi4", "ghi"},
    {"jkl5", "jkl"},
    {"mno6", "mno"},
    {"pqrs7", "pqrs"},
    {"tuv8", "tuv"},
    {"wxyz9", "wxyz"},
};

static const char* const mode_labels[TextInputModeCount] = {"Abc", "abc", "ABC", "123"};

/* ---------------------------------------------------------------------- */
/* Key map                                                                */
/* ---------------------------------------------------------------------- */

static KeyType text_input_key_type(uint8_t row, uint8_t column, uint8_t* digit) {
    if(row >= SAVE_ROW) return KeyTypeSave;
    if(row < 3) {
        *digit = row * KEYPAD_COLUMNS + column + 1;
        return KeyTypeDigit;
    }
    if(column == 0) return KeyTypeMode;
    if(column == 2) return KeyTypeDelete;
    *digit = 0;
    return KeyTypeDigit;
}

static char text_input_to_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static size_t text_input_length(const TextInputModel* model) {
    if(!model->text_buffer || model->clear_default_text) return 0;
    return strlen(model->text_buffer);
}

/** Whether a new letter typed now would be uppercase */
static bool text_input_next_is_upper(const TextInputModel* model) {
    if(model->mode == TextInputModeUpper) return true;
    if(model->mode != TextInputModeAbc) return false;

    size_t length = text_input_length(model);
    if(length == 0) return true;
    char prev = model->text_buffer[length - 1];
    return prev == ' ' || prev == '_' || prev == '-';
}

/* ---------------------------------------------------------------------- */
/* Editing                                                                */
/* ---------------------------------------------------------------------- */

static void text_input_commit_pending(TextInput* text_input, TextInputModel* model) {
    if(model->pending_active) {
        furi_timer_stop(text_input->tap_timer);
        model->pending_active = false;
    }
}

static void text_input_expire_pending(TextInputModel* model) {
    if(model->pending_active && (int32_t)(furi_get_tick() - model->pending_deadline) >= 0) {
        model->pending_active = false;
    }
}

static void text_input_drop_default(TextInputModel* model) {
    if(model->clear_default_text) {
        if(model->text_buffer && model->text_buffer_size > 0) model->text_buffer[0] = '\0';
        model->clear_default_text = false;
    }
}

static bool text_input_append(TextInputModel* model, char c) {
    if(!model->text_buffer || model->text_buffer_size == 0) return false;
    size_t length = strlen(model->text_buffer);
    if(length + 1 >= model->text_buffer_size) return false;
    model->text_buffer[length] = c;
    model->text_buffer[length + 1] = '\0';
    return true;
}

static void text_input_arm_pending(TextInput* text_input, TextInputModel* model) {
    uint32_t ticks = furi_ms_to_ticks(TEXT_INPUT_TAP_TIMEOUT_MS);
    model->pending_deadline = furi_get_tick() + ticks;
    furi_timer_start(text_input->tap_timer, ticks);
}

static char text_input_pending_char(const TextInputModel* model) {
    char c = t9_keys[model->pending_key].chars[model->pending_index];
    return model->pending_upper ? text_input_to_upper(c) : c;
}

static void text_input_insert_char(TextInput* text_input, TextInputModel* model, char c) {
    text_input_commit_pending(text_input, model);
    text_input_drop_default(model);
    text_input_append(model, c);
}

static void
    text_input_press_digit_key(TextInput* text_input, TextInputModel* model, uint8_t digit) {
    if(!model->text_buffer) return;

    if(model->mode == TextInputModeDigits) {
        text_input_insert_char(text_input, model, (char)('0' + digit));
        return;
    }

    text_input_expire_pending(model);

    if(model->pending_active && model->pending_key == digit) {
        // Cycle the pending char in place
        size_t length = strlen(model->text_buffer);
        size_t count = strlen(t9_keys[digit].chars);
        model->pending_index = (uint8_t)((model->pending_index + 1) % count);
        if(length > 0) model->text_buffer[length - 1] = text_input_pending_char(model);
        text_input_arm_pending(text_input, model);
        return;
    }

    text_input_commit_pending(text_input, model);
    text_input_drop_default(model);

    model->pending_key = digit;
    model->pending_index = 0;
    model->pending_upper = text_input_next_is_upper(model);
    if(text_input_append(model, text_input_pending_char(model))) {
        model->pending_active = true;
        text_input_arm_pending(text_input, model);
    }
}

static void text_input_backspace(TextInput* text_input, TextInputModel* model) {
    text_input_commit_pending(text_input, model);
    if(!model->text_buffer || model->text_buffer_size == 0) return;
    if(model->clear_default_text) {
        text_input_drop_default(model);
        return;
    }
    size_t length = strlen(model->text_buffer);
    if(length > 0) model->text_buffer[length - 1] = '\0';
}

static void text_input_clear(TextInput* text_input, TextInputModel* model) {
    text_input_commit_pending(text_input, model);
    if(model->text_buffer && model->text_buffer_size > 0) model->text_buffer[0] = '\0';
    model->clear_default_text = false;
}

static void text_input_save(TextInput* text_input, TextInputModel* model) {
    text_input_commit_pending(text_input, model);
    if(!model->text_buffer) return;

    size_t length = strlen(model->text_buffer);
    if(model->validator_callback &&
       !model->validator_callback(
           model->text_buffer, model->validator_text, model->validator_callback_context)) {
        model->validator_message_visible = true;
        furi_timer_start(text_input->timer, furi_kernel_get_tick_frequency() * 4);
    } else if(model->callback != NULL && length >= model->minimum_length) {
        model->callback(model->callback_context);
    }
    model->clear_default_text = false;
}

/* ---------------------------------------------------------------------- */
/* Navigation                                                             */
/* ---------------------------------------------------------------------- */

static void text_input_handle_up(TextInputModel* model) {
    if(model->selected_row == 0) {
        model->selected_row = SAVE_ROW;
    } else {
        model->selected_row--;
    }
}

static void text_input_handle_down(TextInputModel* model) {
    if(model->selected_row >= SAVE_ROW) {
        model->selected_row = 0;
    } else {
        model->selected_row++;
    }
}

static void text_input_handle_left(TextInputModel* model) {
    if(model->selected_row >= SAVE_ROW) return;
    if(model->selected_column == 0) {
        model->selected_column = KEYPAD_COLUMNS - 1;
    } else {
        model->selected_column--;
    }
}

static void text_input_handle_right(TextInputModel* model) {
    if(model->selected_row >= SAVE_ROW) return;
    model->selected_column = (model->selected_column + 1) % KEYPAD_COLUMNS;
}

static void text_input_handle_ok(TextInput* text_input, TextInputModel* model, bool long_press) {
    uint8_t digit = 0;
    KeyType type = text_input_key_type(model->selected_row, model->selected_column, &digit);

    switch(type) {
    case KeyTypeDigit:
        if(long_press) {
            text_input_insert_char(text_input, model, (char)('0' + digit));
        } else {
            text_input_press_digit_key(text_input, model, digit);
        }
        break;
    case KeyTypeMode:
        text_input_commit_pending(text_input, model);
        if(long_press) {
            model->mode = model->mode == TextInputModeDigits ? TextInputModeAbc :
                                                               TextInputModeDigits;
        } else {
            model->mode = (TextInputMode)((model->mode + 1) % TextInputModeCount);
        }
        break;
    case KeyTypeDelete:
        if(long_press) {
            text_input_clear(text_input, model);
        } else {
            text_input_backspace(text_input, model);
        }
        break;
    case KeyTypeSave:
        text_input_save(text_input, model);
        break;
    }
}

/* ---------------------------------------------------------------------- */
/* Drawing                                                                */
/* ---------------------------------------------------------------------- */

/** Visible width of a FontSecondary string, counting a trailing space */
static uint16_t text_input_text_width(Canvas* canvas, const char* text) {
    uint16_t width = canvas_string_width(canvas, text);
    size_t length = strlen(text);
    if(length > 0 && text[length - 1] == ' ') width += 3;
    return width;
}

static void text_input_draw_space_glyph(Canvas* canvas, int32_t x, int32_t baseline) {
    canvas_draw_line(canvas, x, baseline - 1, x + 4, baseline - 1);
    canvas_draw_line(canvas, x, baseline - 3, x, baseline - 1);
    canvas_draw_line(canvas, x + 4, baseline - 3, x + 4, baseline - 1);
}

static void text_input_draw_header(Canvas* canvas, const char* header) {
    char buffer[48];
    snprintf(buffer, sizeof(buffer), "%s", header ? header : "");

    if(canvas_string_width(canvas, buffer) > HEADER_MAX_WIDTH) {
        const uint16_t ellipsis = canvas_string_width(canvas, "...");
        size_t length = strlen(buffer);
        if(length > sizeof(buffer) - 4) {
            length = sizeof(buffer) - 4;
            buffer[length] = '\0';
        }
        while(length > 0 && canvas_string_width(canvas, buffer) + ellipsis > HEADER_MAX_WIDTH) {
            buffer[--length] = '\0';
        }
        while(length > 0 && buffer[length - 1] == ' ') {
            buffer[--length] = '\0';
        }
        memcpy(&buffer[length], "...", 4);
    }

    canvas_draw_str_aligned(canvas, 2, 1, AlignLeft, AlignTop, buffer);
    canvas_draw_line(canvas, 2, 12, 61, 12);
}

static void text_input_draw_text_box(Canvas* canvas, const TextInputModel* model) {
    canvas_draw_rframe(canvas, TEXT_BOX_X, TEXT_BOX_Y, TEXT_BOX_W, TEXT_BOX_H, 3);

    const char* text = model->text_buffer ? model->text_buffer : "";
    int32_t start_x = TEXT_LEFT;

    if(text_input_text_width(canvas, text) > TEXT_AVAIL_WIDTH) {
        canvas_draw_str(canvas, TEXT_LEFT, TEXT_BASELINE, "...");
        const uint16_t prefix = canvas_string_width(canvas, "...") + TEXT_ELLIPSIS_GAP;
        start_x += prefix;
        while(*text && text_input_text_width(canvas, text) > TEXT_AVAIL_WIDTH - prefix) {
            text++;
        }
    }

    const size_t length = strlen(text);
    const int32_t end_x = start_x + text_input_text_width(canvas, text);

    if(model->clear_default_text && length > 0) {
        canvas_draw_rbox(canvas, start_x - 1, TEXT_BASELINE - 8, end_x - start_x + 2, 10, 1);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, start_x, TEXT_BASELINE, text);
        canvas_set_color(canvas, ColorBlack);
        return;
    }

    canvas_draw_str(canvas, start_x, TEXT_BASELINE, text);

    if(model->pending_active && length > 0) {
        const char last = text[length - 1];
        int32_t last_width = 3;
        if(last != ' ') {
            last_width = (int32_t)canvas_glyph_width(canvas, (uint8_t)last) - 1;
            if(last_width < 2) last_width = 2;
        }
        canvas_draw_line(
            canvas, end_x - last_width, TEXT_BASELINE + 2, end_x - 1, TEXT_BASELINE + 2);
    } else {
        canvas_draw_line(canvas, end_x + 1, TEXT_BASELINE - 8, end_x + 1, TEXT_BASELINE + 1);
    }
}

/** Draw a key label centred in the key; fall back to a "w-z" range when too wide */
static void
    text_input_draw_key_label(Canvas* canvas, int32_t key_x, int32_t key_y, const char* label) {
    const int32_t baseline = key_y + 10;
    const int32_t inner = KEY_WIDTH - 2;
    const int32_t width = canvas_string_width(canvas, label);

    if(width <= inner) {
        canvas_draw_str(canvas, key_x + (KEY_WIDTH - width + 1) / 2, baseline, label);
        return;
    }

    // Range form: first char, 3 px dash, last char
    char first[2] = {label[0], '\0'};
    char last[2] = {label[strlen(label) - 1], '\0'};
    const int32_t first_w = canvas_string_width(canvas, first);
    const int32_t last_w = canvas_string_width(canvas, last);
    const int32_t total = first_w + 1 + 3 + 1 + last_w;
    int32_t x = key_x + (KEY_WIDTH - total + 1) / 2;

    canvas_draw_str(canvas, x, baseline, first);
    x += first_w + 1;
    canvas_draw_line(canvas, x, baseline - 4, x + 2, baseline - 4);
    x += 3 + 1;
    canvas_draw_str(canvas, x, baseline, last);
}

static void text_input_draw_backspace_glyph(Canvas* canvas, int32_t key_x, int32_t key_y) {
    const int32_t x = key_x + 3;
    const int32_t cy = key_y + 6;
    canvas_draw_line(canvas, x, cy, x + 4, cy - 4);
    canvas_draw_line(canvas, x + 4, cy - 4, x + 12, cy - 4);
    canvas_draw_line(canvas, x + 12, cy - 4, x + 12, cy + 4);
    canvas_draw_line(canvas, x + 12, cy + 4, x + 4, cy + 4);
    canvas_draw_line(canvas, x + 4, cy + 4, x, cy);
    canvas_draw_line(canvas, x + 6, cy - 2, x + 10, cy + 2);
    canvas_draw_line(canvas, x + 6, cy + 2, x + 10, cy - 2);
}

static void text_input_draw_keypad(Canvas* canvas, const TextInputModel* model) {
    const bool upper = text_input_next_is_upper(model);

    for(uint8_t row = 0; row < KEYPAD_ROWS; row++) {
        for(uint8_t column = 0; column < KEYPAD_COLUMNS; column++) {
            const int32_t x = KEYPAD_X + column * KEY_PITCH_X;
            const int32_t y = KEYPAD_Y + row * KEY_PITCH_Y;
            const bool focused = model->selected_row == row && model->selected_column == column;

            canvas_set_color(canvas, ColorBlack);
            if(focused) {
                canvas_draw_rbox(canvas, x, y, KEY_WIDTH, KEY_HEIGHT, 2);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_draw_rframe(canvas, x, y, KEY_WIDTH, KEY_HEIGHT, 2);
            }

            uint8_t digit = 0;
            KeyType type = text_input_key_type(row, column, &digit);
            if(type == KeyTypeMode) {
                text_input_draw_key_label(canvas, x, y, mode_labels[model->mode]);
            } else if(type == KeyTypeDelete) {
                text_input_draw_backspace_glyph(canvas, x, y);
            } else if(model->mode == TextInputModeDigits) {
                char label[2] = {(char)('0' + digit), '\0'};
                text_input_draw_key_label(canvas, x, y, label);
            } else {
                char label[8];
                snprintf(label, sizeof(label), "%s", t9_keys[digit].label);
                if(upper) {
                    for(char* p = label; *p; p++)
                        *p = text_input_to_upper(*p);
                }
                text_input_draw_key_label(canvas, x, y, label);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void text_input_draw_save(Canvas* canvas, const TextInputModel* model) {
    canvas_set_font(canvas, FontPrimary);
    if(model->selected_row == SAVE_ROW) {
        canvas_draw_rbox(canvas, SAVE_X, SAVE_Y, SAVE_W, SAVE_H, 4);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, SAVE_X, SAVE_Y, SAVE_W, SAVE_H, 4);
    }
    canvas_draw_str_aligned(
        canvas, SAVE_X + SAVE_W / 2, SAVE_Y + 3, AlignCenter, AlignTop, "Save");
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
}

static void text_input_draw_preview(Canvas* canvas, const TextInputModel* model) {
    const char* chars = t9_keys[model->pending_key].chars;
    const size_t count = strlen(chars);
    const int32_t gap = 4;

    int32_t widths[8] = {0};
    int32_t total = 0;
    for(size_t i = 0; i < count && i < COUNT_OF(widths); i++) {
        char c = model->pending_upper ? text_input_to_upper(chars[i]) : chars[i];
        char str[2] = {c, '\0'};
        widths[i] = c == ' ' ? 5 : canvas_string_width(canvas, str);
        total += widths[i] + (i > 0 ? gap : 0);
    }

    int32_t x = (64 - total) / 2;
    for(size_t i = 0; i < count && i < COUNT_OF(widths); i++) {
        char c = model->pending_upper ? text_input_to_upper(chars[i]) : chars[i];
        char str[2] = {c, '\0'};
        const bool current = i == model->pending_index;
        if(current) {
            canvas_draw_box(canvas, x - 2, STRIP_Y, widths[i] + 4, STRIP_H);
            canvas_set_color(canvas, ColorWhite);
        }
        if(c == ' ') {
            text_input_draw_space_glyph(canvas, x, STRIP_BASELINE);
        } else {
            canvas_draw_str(canvas, x, STRIP_BASELINE, str);
        }
        canvas_set_color(canvas, ColorBlack);
        x += widths[i] + gap;
    }
}

static void text_input_draw_status(Canvas* canvas, const TextInputModel* model) {
    if(model->pending_active) {
        text_input_draw_preview(canvas, model);
        return;
    }

    // Mode chip (square corners: a chip states a condition)
    const char* mode = mode_labels[model->mode];
    const int32_t mode_w = canvas_string_width(canvas, mode);
    canvas_draw_frame(canvas, 2, STRIP_Y, mode_w + 6, STRIP_H);
    canvas_draw_str(canvas, 5, STRIP_BASELINE, mode);

    // Hint for what a hold on the focused key does
    char hint[16] = {0};
    uint8_t digit = 0;
    KeyType type = text_input_key_type(model->selected_row, model->selected_column, &digit);
    switch(type) {
    case KeyTypeDigit:
        if(model->mode != TextInputModeDigits) {
            snprintf(hint, sizeof(hint), "Hold %u", (unsigned)digit);
            break;
        }
        /* fall through */
    case KeyTypeSave:
        if(model->text_buffer && model->text_buffer_size > 0) {
            snprintf(
                hint,
                sizeof(hint),
                "%u/%u",
                (unsigned)text_input_length(model),
                (unsigned)(model->text_buffer_size - 1));
        }
        break;
    case KeyTypeMode:
        snprintf(
            hint, sizeof(hint), "Hold %s", model->mode == TextInputModeDigits ? "Abc" : "123");
        break;
    case KeyTypeDelete:
        snprintf(hint, sizeof(hint), "Hold clr");
        break;
    }

    if(hint[0]) {
        canvas_draw_str(canvas, 62 - canvas_string_width(canvas, hint), STRIP_BASELINE, hint);
    }
}

static void text_input_draw_error(Canvas* canvas, const TextInputModel* model) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 4, 26, 56, 72);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 4, 26, 56, 72, 3);
    canvas_draw_rframe(canvas, 5, 27, 54, 70, 2);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 9, 39, "Error");
    canvas_draw_line(canvas, 9, 42, 54, 42);

    canvas_set_font(canvas, FontSecondary);
    elements_text_box(
        canvas,
        9,
        45,
        46,
        48,
        AlignLeft,
        AlignTop,
        furi_string_get_cstr(model->validator_text),
        true);
}

static void text_input_view_draw_callback(Canvas* canvas, void* _model) {
    TextInputModel* model = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    text_input_draw_header(canvas, model->header);
    text_input_draw_text_box(canvas, model);
    text_input_draw_keypad(canvas, model);
    text_input_draw_save(canvas, model);
    text_input_draw_status(canvas, model);

    if(model->validator_message_visible) {
        text_input_draw_error(canvas, model);
    }
}

/* ---------------------------------------------------------------------- */
/* Input                                                                  */
/* ---------------------------------------------------------------------- */

static bool text_input_handle_nav(TextInput* text_input, TextInputModel* model, InputKey key) {
    switch(key) {
    case InputKeyUp:
        text_input_commit_pending(text_input, model);
        text_input_handle_up(model);
        return true;
    case InputKeyDown:
        text_input_commit_pending(text_input, model);
        text_input_handle_down(model);
        return true;
    case InputKeyLeft:
        text_input_commit_pending(text_input, model);
        text_input_handle_left(model);
        return true;
    case InputKeyRight:
        text_input_commit_pending(text_input, model);
        text_input_handle_right(model);
        return true;
    default:
        return false;
    }
}

static bool text_input_view_input_callback(InputEvent* event, void* context) {
    TextInput* text_input = context;
    furi_assert(text_input);

    bool consumed = false;

    // Acquire model
    TextInputModel* model = view_get_model(text_input->view);

    if((!(event->type == InputTypePress) && !(event->type == InputTypeRelease)) &&
       model->validator_message_visible) {
        model->validator_message_visible = false;
        consumed = true;
    } else if(event->type == InputTypeShort) {
        if(event->key == InputKeyOk) {
            text_input_handle_ok(text_input, model, false);
            consumed = true;
        } else {
            consumed = text_input_handle_nav(text_input, model, event->key);
        }
    } else if(event->type == InputTypeLong) {
        if(event->key == InputKeyOk) {
            text_input_handle_ok(text_input, model, true);
            consumed = true;
        } else if(event->key == InputKeyBack) {
            text_input_backspace(text_input, model);
            consumed = true;
        } else {
            consumed = text_input_handle_nav(text_input, model, event->key);
        }
    } else if(event->type == InputTypeRepeat) {
        if(event->key == InputKeyOk) {
            consumed = true;
        } else if(event->key == InputKeyBack) {
            text_input_backspace(text_input, model);
            consumed = true;
        } else {
            consumed = text_input_handle_nav(text_input, model, event->key);
        }
    }

    // Commit model
    view_commit_model(text_input->view, consumed);

    return consumed;
}

/* ---------------------------------------------------------------------- */
/* Timers and lifecycle                                                   */
/* ---------------------------------------------------------------------- */

void text_input_timer_callback(void* context) {
    furi_assert(context);
    TextInput* text_input = context;

    with_view_model(
        text_input->view,
        TextInputModel * model,
        { model->validator_message_visible = false; },
        true);
}

static void text_input_tap_timer_callback(void* context) {
    furi_assert(context);
    TextInput* text_input = context;

    bool update = false;
    with_view_model(
        text_input->view,
        TextInputModel * model,
        {
            // A tap may have re-armed the cycle while this callback waited for the lock
            if(model->pending_active) {
                text_input_expire_pending(model);
                update = !model->pending_active;
            }
        },
        update);
}

static void text_input_view_exit_callback(void* context) {
    furi_assert(context);
    TextInput* text_input = context;

    furi_timer_stop(text_input->tap_timer);
    with_view_model(
        text_input->view, TextInputModel * model, { model->pending_active = false; }, false);
}

TextInput* text_input_alloc(void) {
    TextInput* text_input = malloc(sizeof(TextInput));
    text_input->view = view_alloc();
    view_set_context(text_input->view, text_input);
    view_set_orientation(text_input->view, ViewOrientationVertical);
    view_set_adaptive(text_input->view, true);
    view_allocate_model(text_input->view, ViewModelTypeLocking, sizeof(TextInputModel));
    view_set_draw_callback(text_input->view, text_input_view_draw_callback);
    view_set_input_callback(text_input->view, text_input_view_input_callback);
    view_set_exit_callback(text_input->view, text_input_view_exit_callback);

    text_input->timer = furi_timer_alloc(text_input_timer_callback, FuriTimerTypeOnce, text_input);
    text_input->tap_timer =
        furi_timer_alloc(text_input_tap_timer_callback, FuriTimerTypeOnce, text_input);

    with_view_model(
        text_input->view,
        TextInputModel * model,
        { model->validator_text = furi_string_alloc(); },
        false);

    text_input_reset(text_input);

    return text_input;
}

void text_input_free(TextInput* text_input) {
    furi_check(text_input);

    // Send stop command
    furi_timer_stop(text_input->tap_timer);
    furi_timer_stop(text_input->timer);
    // Release allocated memory (furi_timer_free flushes pending callbacks)
    furi_timer_free(text_input->tap_timer);
    furi_timer_free(text_input->timer);

    with_view_model(
        text_input->view,
        TextInputModel * model,
        { furi_string_free(model->validator_text); },
        false);

    view_free(text_input->view);

    free(text_input);
}

void text_input_reset(TextInput* text_input) {
    furi_check(text_input);
    furi_timer_stop(text_input->tap_timer);
    view_set_orientation(text_input->view, ViewOrientationVertical);
    with_view_model(
        text_input->view,
        TextInputModel * model,
        {
            model->header = "";
            model->selected_row = 0;
            model->selected_column = 1;
            model->minimum_length = 1;
            model->clear_default_text = false;
            model->text_buffer = NULL;
            model->text_buffer_size = 0;
            model->callback = NULL;
            model->callback_context = NULL;
            model->mode = TextInputModeAbc;
            model->pending_active = false;
            model->pending_key = 0;
            model->pending_index = 0;
            model->pending_upper = false;
            model->pending_deadline = 0;
            model->validator_callback = NULL;
            model->validator_callback_context = NULL;
            furi_string_reset(model->validator_text);
            model->validator_message_visible = false;
        },
        true);
}

View* text_input_get_view(TextInput* text_input) {
    furi_check(text_input);
    return text_input->view;
}

void text_input_set_result_callback(
    TextInput* text_input,
    TextInputCallback callback,
    void* callback_context,
    char* text_buffer,
    size_t text_buffer_size,
    bool clear_default_text) {
    furi_check(text_input);
    furi_timer_stop(text_input->tap_timer);
    with_view_model(
        text_input->view,
        TextInputModel * model,
        {
            model->callback = callback;
            model->callback_context = callback_context;
            model->text_buffer = text_buffer;
            model->text_buffer_size = text_buffer_size;
            model->clear_default_text = clear_default_text;
            model->mode = TextInputModeAbc;
            model->pending_active = false;
            // Focus "abc": type immediately, or press Up once to reach Save
            model->selected_row = 0;
            model->selected_column = 1;
            if(text_buffer && text_buffer_size > 0) {
                text_buffer[text_buffer_size - 1] = '\0';
            }
        },
        true);
}

void text_input_set_minimum_length(TextInput* text_input, size_t minimum_length) {
    with_view_model(
        text_input->view,
        TextInputModel * model,
        { model->minimum_length = minimum_length; },
        true);
}

void text_input_set_validator(
    TextInput* text_input,
    TextInputValidatorCallback callback,
    void* callback_context) {
    furi_check(text_input);
    with_view_model(
        text_input->view,
        TextInputModel * model,
        {
            model->validator_callback = callback;
            model->validator_callback_context = callback_context;
        },
        true);
}

TextInputValidatorCallback text_input_get_validator_callback(TextInput* text_input) {
    furi_check(text_input);
    TextInputValidatorCallback validator_callback = NULL;
    with_view_model(
        text_input->view,
        TextInputModel * model,
        { validator_callback = model->validator_callback; },
        false);
    return validator_callback;
}

void* text_input_get_validator_callback_context(TextInput* text_input) {
    furi_check(text_input);
    void* validator_callback_context = NULL;
    with_view_model(
        text_input->view,
        TextInputModel * model,
        { validator_callback_context = model->validator_callback_context; },
        false);
    return validator_callback_context;
}

void text_input_set_header_text(TextInput* text_input, const char* text) {
    furi_check(text_input);
    with_view_model(text_input->view, TextInputModel * model, { model->header = text; }, true);
}
