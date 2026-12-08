#include "byte_input.h"

#include <gui/elements.h>
#include <furi.h>
#include <assets_icons.h>
#include "kinetic_portrait.h"

/** ByteInput type */
struct ByteInput {
    View* view;
};

typedef struct {
    const uint8_t value;
    const uint8_t x;
    const uint8_t y;
} ByteInputKey;

typedef struct {
    const char* header;
    uint8_t* bytes;
    uint8_t bytes_count;

    ByteInputCallback input_callback;
    ByteChangedCallback changed_callback;
    void* callback_context;

    bool selected_high_nibble;
    uint8_t selected_byte;
    int8_t selected_row; // row -2 - mini_editor, -1 - input, row 0 & 1 - keyboard
    uint8_t selected_column;
    uint8_t first_visible_byte;
} ByteInputModel;

// KineticOS portrait hex keypad (64 x 128): four rows of four digits, then a
// Delete / Save row. Key x/y are the top-left of each key cell.
#define BYTE_INPUT_KEY_W      (13)
#define BYTE_INPUT_KEY_H      (13)
#define BYTE_INPUT_WIDE_KEY_W (28)
#define BYTE_INPUT_FIELD_Y    (19)
#define BYTE_INPUT_FIELD_H    (15)
#define BYTE_INPUT_CELL_W     (14)
#define BYTE_INPUT_FIELD_X    (4)

static const int8_t keyboard_row_count = 5;
static const uint8_t enter_symbol = '\r';
static const uint8_t backspace_symbol = '\b';
static const uint8_t max_drawable_bytes = 4;

static const ByteInputKey keyboard_keys_row_1[] = {
    {'0', 3, 51},
    {'1', 18, 51},
    {'2', 33, 51},
    {'3', 48, 51},
};

static const ByteInputKey keyboard_keys_row_2[] = {
    {'4', 3, 65},
    {'5', 18, 65},
    {'6', 33, 65},
    {'7', 48, 65},
};

static const ByteInputKey keyboard_keys_row_3[] = {
    {'8', 3, 79},
    {'9', 18, 79},
    {'A', 33, 79},
    {'B', 48, 79},
};

static const ByteInputKey keyboard_keys_row_4[] = {
    {'C', 3, 93},
    {'D', 18, 93},
    {'E', 33, 93},
    {'F', 48, 93},
};

static const ByteInputKey keyboard_keys_row_5[] = {
    {backspace_symbol, 3, 110},
    {enter_symbol, 33, 110},
};

/** Get row size
 *
 * @param      row_index  Index of row
 *
 * @return     uint8_t Row size
 */
static uint8_t byte_input_get_row_size(uint8_t row_index) {
    uint8_t row_size = 0;

    switch(row_index + 1) {
    case 1:
        row_size = COUNT_OF(keyboard_keys_row_1);
        break;
    case 2:
        row_size = COUNT_OF(keyboard_keys_row_2);
        break;
    case 3:
        row_size = COUNT_OF(keyboard_keys_row_3);
        break;
    case 4:
        row_size = COUNT_OF(keyboard_keys_row_4);
        break;
    case 5:
        row_size = COUNT_OF(keyboard_keys_row_5);
        break;
    default:
        furi_crash();
    }

    return row_size;
}

/** Get row pointer
 *
 * @param      row_index  Index of row
 *
 * @return     const ByteInputKey* Row pointer
 */
static const ByteInputKey* byte_input_get_row(uint8_t row_index) {
    const ByteInputKey* row = NULL;

    switch(row_index + 1) {
    case 1:
        row = keyboard_keys_row_1;
        break;
    case 2:
        row = keyboard_keys_row_2;
        break;
    case 3:
        row = keyboard_keys_row_3;
        break;
    case 4:
        row = keyboard_keys_row_4;
        break;
    case 5:
        row = keyboard_keys_row_5;
        break;
    default:
        furi_crash();
    }

    return row;
}

/** Get text from nibble
 *
 * @param      byte         byte value
 * @param      high_nibble  Get from high nibble, otherwise low nibble
 *
 * @return     char nibble text
 */
static char byte_input_get_nibble_text(uint8_t byte, bool high_nibble) {
    if(high_nibble) {
        byte = byte >> 4;
    }
    byte = byte & 0x0F;

    switch(byte & 0x0F) {
    case 0x0:
    case 0x1:
    case 0x2:
    case 0x3:
    case 0x4:
    case 0x5:
    case 0x6:
    case 0x7:
    case 0x8:
    case 0x9:
        byte = byte + '0';
        break;
    case 0xA:
    case 0xB:
    case 0xC:
    case 0xD:
    case 0xE:
    case 0xF:
        byte = byte - 0xA + 'A';
        break;
    default:
        byte = '!';
        break;
    }

    return byte;
}

const char num_to_char[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};

/** Draw the byte field: up to four bytes, focused byte framed, the active
 *  nibble inverted. field_selected inverts the whole field.
 *
 * @param      canvas  The canvas
 * @param      model   The model
 */
static void byte_input_draw_input(Canvas* canvas, ByteInputModel* model) {
    const bool field_selected = model->selected_row == -1;
    const int32_t text_y = BYTE_INPUT_FIELD_Y + 11;

    canvas_set_color(canvas, ColorBlack);
    if(field_selected) {
        canvas_draw_rbox(canvas, 1, BYTE_INPUT_FIELD_Y, 62, BYTE_INPUT_FIELD_H, 4);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, 1, BYTE_INPUT_FIELD_Y, 62, BYTE_INPUT_FIELD_H, 4);
    }

    canvas_set_font(canvas, FontKeyboard);
    const uint8_t visible = MIN(model->bytes_count, max_drawable_bytes);
    for(uint8_t i = model->first_visible_byte; i < model->first_visible_byte + visible; i++) {
        const int32_t x = BYTE_INPUT_FIELD_X + (i - model->first_visible_byte) * BYTE_INPUT_CELL_W;
        const bool more_left = model->first_visible_byte > 0 && i == model->first_visible_byte;
        const bool more_right = model->bytes_count - model->first_visible_byte > max_drawable_bytes &&
                                i == model->first_visible_byte + visible - 1;

        if(i == model->selected_byte) {
            // Focus cell, active nibble inverted
            canvas_draw_frame(canvas, x, text_y - 10, BYTE_INPUT_CELL_W + 1, 12);
            if(field_selected) {
                canvas_draw_glyph(
                    canvas, x + 2, text_y, byte_input_get_nibble_text(model->bytes[i], true));
                canvas_draw_glyph(
                    canvas, x + 8, text_y, byte_input_get_nibble_text(model->bytes[i], false));
            } else {
                const bool high = model->selected_high_nibble;
                canvas_draw_box(canvas, high ? x + 1 : x + 7, text_y - 9, 7, 10);
                canvas_set_color(canvas, high ? ColorWhite : ColorBlack);
                canvas_draw_glyph(
                    canvas, x + 2, text_y, byte_input_get_nibble_text(model->bytes[i], true));
                canvas_set_color(canvas, high ? ColorBlack : ColorWhite);
                canvas_draw_glyph(
                    canvas, x + 8, text_y, byte_input_get_nibble_text(model->bytes[i], false));
                canvas_set_color(canvas, ColorBlack);
            }
        } else {
            if(more_left) {
                canvas_draw_icon(canvas, x + 2, text_y - 7, &I_More_data_placeholder_5x7);
            } else {
                canvas_draw_glyph(
                    canvas, x + 2, text_y, byte_input_get_nibble_text(model->bytes[i], true));
            }
            if(more_right) {
                canvas_draw_icon(canvas, x + 8, text_y - 7, &I_More_data_placeholder_5x7);
            } else {
                canvas_draw_glyph(
                    canvas, x + 8, text_y, byte_input_get_nibble_text(model->bytes[i], false));
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);

    // Position line under the field
    char str[24];
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        str, sizeof(str), "Byte %u/%u",
        (unsigned)(model->selected_byte + 1),
        (unsigned)model->bytes_count);
    canvas_draw_str_aligned(
        canvas, 32, BYTE_INPUT_FIELD_Y + BYTE_INPUT_FIELD_H + 4, AlignCenter, AlignTop, str);
}

/** Mini editor (row -2): Up/Down change the active nibble */
static void byte_input_draw_mini_editor(Canvas* canvas, ByteInputModel* model) {
    char str[24];
    const uint8_t value = model->bytes_count ? model->bytes[model->selected_byte] : 0;

    canvas_set_font(canvas, FontSecondary);
    snprintf(str, sizeof(str), "Dec %u", (unsigned)value);
    canvas_draw_str_aligned(canvas, 32, 54, AlignCenter, AlignTop, str);
    canvas_draw_str_aligned(canvas, 32, 68, AlignCenter, AlignTop, "Up/Dn: value");
    canvas_draw_str_aligned(canvas, 32, 79, AlignCenter, AlignTop, "Back: keys");
    kinetic_portrait_button(canvas, 115, KineticPortraitButtonCenter, "Save");
}

/** Set nibble at position
 *
 * @param      data         where to set nibble
 * @param      position     byte position
 * @param      value        char value
 * @param      high_nibble  set high nibble
 */
static void byte_input_set_nibble(uint8_t* data, uint8_t position, char value, bool high_nibble) {
    switch(value) {
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
        value = value - '0';
        break;
    case 'A':
    case 'B':
    case 'C':
    case 'D':
    case 'E':
    case 'F':
        value = value - 'A' + 10;
        break;
    default:
        value = 0;
        break;
    }

    if(high_nibble) {
        data[position] &= 0x0F;
        data[position] |= value << 4;
    } else {
        data[position] &= 0xF0;
        data[position] |= value;
    }
}

/** What currently selected
 *
 * @param      model  The model
 *
 * @return     true - keyboard selected, false - input selected
 */
static bool byte_input_keyboard_selected(ByteInputModel* model) {
    return model->selected_row >= 0;
}

/** Do transition from keyboard
 *
 * @param      model  The model
 */
static void byte_input_transition_from_keyboard(ByteInputModel* model) {
    model->selected_row += 1;
    model->selected_high_nibble = true;
}

/** Increase selected byte position
 *
 * @param      model  The model
 */
static void byte_input_inc_selected_byte(ByteInputModel* model) {
    if(model->selected_byte < model->bytes_count - 1) {
        model->selected_byte += 1;

        if(model->bytes_count > max_drawable_bytes) {
            if(model->selected_byte - model->first_visible_byte > (max_drawable_bytes - 2)) {
                if(model->first_visible_byte < model->bytes_count - max_drawable_bytes) {
                    model->first_visible_byte++;
                }
            }
        }
    }
}

static void byte_input_inc_selected_byte_mini(ByteInputModel* model) {
    if((model->selected_byte < model->bytes_count - 1) || model->selected_high_nibble) {
        if(!model->selected_high_nibble) {
            model->selected_high_nibble = !model->selected_high_nibble; //-V547
            byte_input_inc_selected_byte(model);
        } else {
            model->selected_high_nibble = !model->selected_high_nibble; //-V547
        }
    }
}

/** Decrease selected byte position
 *
 * @param      model  The model
 */
static void byte_input_dec_selected_byte(ByteInputModel* model) {
    if(model->selected_byte > 0) {
        model->selected_byte -= 1;

        furi_assert(model->selected_byte >= model->first_visible_byte);
        if(model->selected_byte - model->first_visible_byte < 1) {
            if(model->first_visible_byte > 0) {
                model->first_visible_byte--;
            }
        }
    }
}

static void byte_input_dec_selected_byte_mini(ByteInputModel* model) {
    if(model->selected_byte > 0 || !model->selected_high_nibble) {
        if(model->selected_high_nibble) {
            model->selected_high_nibble = !model->selected_high_nibble; //-V547
            byte_input_dec_selected_byte(model);
        } else {
            model->selected_high_nibble = !model->selected_high_nibble; //-V547
        }
    }
}

/** Call input callback
 *
 * @param      model  The model
 */
static void byte_input_call_input_callback(ByteInputModel* model) {
    if(model->input_callback != NULL) {
        model->input_callback(model->callback_context);
    }
}

/** Call changed callback
 *
 * @param      model  The model
 */
static void byte_input_call_changed_callback(ByteInputModel* model) {
    if(model->changed_callback != NULL) {
        model->changed_callback(model->callback_context);
    }
}

/** Clear selected byte
 *
 * @param      model  The model
 */

static void byte_input_clear_selected_byte(ByteInputModel* model) {
    model->bytes[model->selected_byte] = 0;
    model->selected_high_nibble = true;
    byte_input_dec_selected_byte(model);
    byte_input_call_changed_callback(model);
}

/** Handle up button
 *
 * @param      model  The model
 */
static void byte_input_clamp_column(ByteInputModel* model) {
    if(byte_input_keyboard_selected(model)) {
        const uint8_t size = byte_input_get_row_size(model->selected_row);
        if(model->selected_column >= size) model->selected_column = size - 1;
    }
}

static void byte_input_handle_up(ByteInputModel* model) {
    if(model->selected_row > -2) {
        if(model->selected_row == keyboard_row_count - 1) {
            // From Delete / Save back to the digit grid: keep the side
            model->selected_column = model->selected_column ? 3 : 0;
        }
        model->selected_row -= 1;
        byte_input_clamp_column(model);
    } else if(model->selected_row == -2) {
        if(!model->selected_high_nibble) {
            model->bytes[model->selected_byte] = (model->bytes[model->selected_byte] & 0xF0) |
                                                 ((model->bytes[model->selected_byte] + 1) & 0x0F);
        } else {
            model->bytes[model->selected_byte] =
                ((model->bytes[model->selected_byte] + 0x10) & 0xF0) |
                (model->bytes[model->selected_byte] & 0x0F);
        }
        byte_input_call_changed_callback(model);
    }
}

/** Handle down button
 *
 * @param      model  The model
 */
static void byte_input_handle_down(ByteInputModel* model) {
    if(model->selected_row != -2) {
        if(byte_input_keyboard_selected(model)) {
            if(model->selected_row < keyboard_row_count - 1) {
                model->selected_row += 1;
                if(model->selected_row == keyboard_row_count - 1) {
                    // Digit columns 0-1 map to Delete, 2-3 to Save
                    model->selected_column = model->selected_column >= 2 ? 1 : 0;
                }
                byte_input_clamp_column(model);
            }
        } else {
            byte_input_transition_from_keyboard(model);
        }
    } else {
        if(!model->selected_high_nibble) {
            model->bytes[model->selected_byte] = (model->bytes[model->selected_byte] & 0xF0) |
                                                 ((model->bytes[model->selected_byte] - 1) & 0x0F);
        } else {
            model->bytes[model->selected_byte] =
                ((model->bytes[model->selected_byte] - 0x10) & 0xF0) |
                (model->bytes[model->selected_byte] & 0x0F);
        }
        byte_input_call_changed_callback(model);
    }
}

/** Handle left button
 *
 * @param      model  The model
 */
static void byte_input_handle_left(ByteInputModel* model) {
    if(byte_input_keyboard_selected(model)) {
        if(model->selected_column > 0) {
            model->selected_column -= 1;
        } else {
            model->selected_column = byte_input_get_row_size(model->selected_row) - 1;
        }
    } else {
        if(model->selected_row != -2) {
            byte_input_dec_selected_byte(model);
        } else {
            byte_input_dec_selected_byte_mini(model);
        }
    }
}

/** Handle right button
 *
 * @param      model  The model
 */
static void byte_input_handle_right(ByteInputModel* model) {
    if(byte_input_keyboard_selected(model)) {
        if(model->selected_column < byte_input_get_row_size(model->selected_row) - 1) {
            model->selected_column += 1;
        } else {
            model->selected_column = 0;
        }
    } else {
        if(model->selected_row != -2) {
            byte_input_inc_selected_byte(model);
        } else {
            byte_input_inc_selected_byte_mini(model);
        }
    }
}

/** Handle OK button
 *
 * @param      model  The model
 */
static void byte_input_handle_ok(ByteInputModel* model) {
    if(byte_input_keyboard_selected(model)) {
        uint8_t value = byte_input_get_row(model->selected_row)[model->selected_column].value;

        if(value == enter_symbol) {
            byte_input_call_input_callback(model);
        } else if(value == backspace_symbol) {
            byte_input_clear_selected_byte(model);
        } else {
            byte_input_set_nibble(
                model->bytes, model->selected_byte, value, model->selected_high_nibble);
            if(model->selected_high_nibble == true) {
                model->selected_high_nibble = false;
            } else {
                byte_input_inc_selected_byte(model);
                model->selected_high_nibble = true;
            }
            byte_input_call_changed_callback(model);
        }
    } else if(model->selected_row == -2) {
        byte_input_call_input_callback(model);
    } else {
        byte_input_transition_from_keyboard(model);
    }
}

/** Draw callback
 *
 * @param      canvas  The canvas
 * @param      _model  The model
 */
static void byte_input_view_draw_callback(Canvas* canvas, void* _model) {
    ByteInputModel* model = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header: title + rule (hint text while the field is focused)
    if(model->selected_row == -1) {
        kinetic_portrait_header(canvas, "Up: edit");
    } else if(model->selected_row == -2) {
        kinetic_portrait_header(canvas, "Edit byte");
    } else {
        kinetic_portrait_header(canvas, model->header);
    }

    byte_input_draw_input(canvas, model);

    if(model->selected_row == -2) {
        byte_input_draw_mini_editor(canvas, model);
        return;
    }

    // Keypad
    for(int8_t row = 0; row < keyboard_row_count; row++) {
        const uint8_t column_count = byte_input_get_row_size(row);
        const ByteInputKey* keys = byte_input_get_row(row);

        for(uint8_t column = 0; column < column_count; column++) {
            const bool selected = model->selected_row == row && model->selected_column == column;
            const bool hinted = model->selected_row == -1 && row == 0 &&
                                model->selected_column == column;
            const int32_t x = keys[column].x;
            const int32_t y = keys[column].y;
            const bool wide = keys[column].value == enter_symbol ||
                              keys[column].value == backspace_symbol;
            const int32_t w = wide ? BYTE_INPUT_WIDE_KEY_W : BYTE_INPUT_KEY_W;

            canvas_set_color(canvas, ColorBlack);
            if(selected) {
                canvas_draw_rbox(canvas, x, y, w, BYTE_INPUT_KEY_H, 3);
                canvas_set_color(canvas, ColorWhite);
            } else if(hinted || wide) {
                canvas_draw_rframe(canvas, x, y, w, BYTE_INPUT_KEY_H, 3);
            }

            if(keys[column].value == enter_symbol) {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str_aligned(
                    canvas, x + w / 2, y + 7, AlignCenter, AlignCenter, "Save");
            } else if(keys[column].value == backspace_symbol) {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str_aligned(canvas, x + w / 2, y + 7, AlignCenter, AlignCenter, "Del");
            } else {
                canvas_set_font(canvas, FontKeyboard);
                canvas_draw_glyph(canvas, x + 4, y + 10, keys[column].value);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

/** Input callback
 *
 * @param      event    The event
 * @param      context  The context
 *
 * @return     true
 * @return     false
 */
static bool byte_input_view_input_callback(InputEvent* event, void* context) {
    ByteInput* byte_input = context;
    furi_assert(byte_input);
    bool consumed = false;

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyLeft:
            with_view_model(
                byte_input->view, ByteInputModel * model, { byte_input_handle_left(model); }, true);
            consumed = true;
            break;
        case InputKeyRight:
            with_view_model(
                byte_input->view,
                ByteInputModel * model,
                { byte_input_handle_right(model); },
                true);
            consumed = true;
            break;
        case InputKeyUp:
            with_view_model(
                byte_input->view, ByteInputModel * model, { byte_input_handle_up(model); }, true);
            consumed = true;
            break;
        case InputKeyDown:
            with_view_model(
                byte_input->view, ByteInputModel * model, { byte_input_handle_down(model); }, true);
            consumed = true;
            break;
        case InputKeyOk:
            with_view_model(
                byte_input->view, ByteInputModel * model, { byte_input_handle_ok(model); }, true);
            consumed = true;
            break;
        default:
            break;
        }
    }

    if(event->type == InputTypeShort && event->key == InputKeyBack) {
        // Back to keyboard
        with_view_model(
            byte_input->view,
            ByteInputModel * model,
            {
                if(model->selected_row == -2) {
                    model->selected_row += 1;
                    consumed = true;
                };
            },
            true);
    }

    if((event->type == InputTypeLong || event->type == InputTypeRepeat) &&
       event->key == InputKeyBack) {
        with_view_model(
            byte_input->view,
            ByteInputModel * model,
            { byte_input_clear_selected_byte(model); },
            true);
        consumed = true;
    }

    return consumed;
}

/** Reset all input-related data in model
 *
 * @param      model  The model
 */
static void byte_input_reset_model_input_data(ByteInputModel* model) {
    model->bytes = NULL;
    model->bytes_count = 0;
    model->selected_high_nibble = true;
    model->selected_byte = 0;
    model->selected_row = 0;
    model->selected_column = 0;
    model->first_visible_byte = 0;
}

ByteInput* byte_input_alloc(void) {
    ByteInput* byte_input = malloc(sizeof(ByteInput));
    byte_input->view = view_alloc();
    // KineticOS: portrait hex keypad, follows the launcher wide flag
    view_set_orientation(byte_input->view, ViewOrientationVertical);
    view_set_adaptive(byte_input->view, true);
    view_set_context(byte_input->view, byte_input);
    view_allocate_model(byte_input->view, ViewModelTypeLocking, sizeof(ByteInputModel));
    view_set_draw_callback(byte_input->view, byte_input_view_draw_callback);
    view_set_input_callback(byte_input->view, byte_input_view_input_callback);

    with_view_model(
        byte_input->view,
        ByteInputModel * model,
        {
            model->header = "";
            model->input_callback = NULL;
            model->changed_callback = NULL;
            model->callback_context = NULL;
            byte_input_reset_model_input_data(model);
        },
        true);

    return byte_input;
}

void byte_input_free(ByteInput* byte_input) {
    furi_check(byte_input);
    view_free(byte_input->view);
    free(byte_input);
}

View* byte_input_get_view(ByteInput* byte_input) {
    furi_check(byte_input);
    return byte_input->view;
}

void byte_input_set_result_callback(
    ByteInput* byte_input,
    ByteInputCallback input_callback,
    ByteChangedCallback changed_callback,
    void* callback_context,
    uint8_t* bytes,
    uint8_t bytes_count) {
    furi_check(byte_input);

    with_view_model(
        byte_input->view,
        ByteInputModel * model,
        {
            byte_input_reset_model_input_data(model);
            model->input_callback = input_callback;
            model->changed_callback = changed_callback;
            model->callback_context = callback_context;
            model->bytes = bytes;
            model->bytes_count = bytes_count;
        },
        true);
}

void byte_input_set_header_text(ByteInput* byte_input, const char* text) {
    furi_check(byte_input);

    with_view_model(byte_input->view, ByteInputModel * model, { model->header = text; }, true);
}
