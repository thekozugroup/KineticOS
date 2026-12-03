#include "transmitter.h"

#include <assets_icons.h>
#include <input/input.h>
#include <gui/elements.h>

struct SubGhzViewTransmitter {
    View* view;
    SubGhzViewTransmitterCallback callback;
    void* context;
};

typedef struct {
    FuriString* frequency_str;
    FuriString* preset_str;
    FuriString* key_str;
    bool show_button;
    SubGhzRadioDeviceType device_type;
    SubGhzViewTransmitterModelType model_type;
    IconAnimation* icon_int_ant;
    IconAnimation* icon_ext_ant;
} SubGhzViewTransmitterModel;

void subghz_view_transmitter_set_callback(
    SubGhzViewTransmitter* subghz_transmitter,
    SubGhzViewTransmitterCallback callback,
    void* context) {
    furi_assert(subghz_transmitter);

    subghz_transmitter->callback = callback;
    subghz_transmitter->context = context;
}

void subghz_view_transmitter_add_data_to_show(
    SubGhzViewTransmitter* subghz_transmitter,
    const char* key_str,
    const char* frequency_str,
    const char* preset_str,
    bool show_button) {
    furi_assert(subghz_transmitter);
    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        {
            furi_string_set(model->key_str, key_str);
            furi_string_set(model->frequency_str, frequency_str);
            furi_string_set(model->preset_str, preset_str);
            model->show_button = show_button;
        },
        true);
}

void subghz_view_transmitter_set_radio_device_type(
    SubGhzViewTransmitter* subghz_transmitter,
    SubGhzRadioDeviceType device_type) {
    furi_assert(subghz_transmitter);
    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        { model->device_type = device_type; },
        true);
}

void subghz_view_transmitter_set_model_type(
    SubGhzViewTransmitter* subghz_transmitter,
    SubGhzViewTransmitterModelType model_type) {
    furi_assert(subghz_transmitter);
    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        { model->model_type = model_type; },
        true);
}

// KineticOS portrait layout (64 x 128, Kinetic UI Kit): frequency title +
// rule, wrapped key data, antenna glyph, pill buttons in the footer.
static void subghz_view_transmitter_pill(
    Canvas* canvas,
    int32_t y,
    const Icon* icon,
    const char* label) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 2, y, 60, 12, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    const int32_t width = canvas_string_width(canvas, label) + icon_get_width(icon) + 3;
    const int32_t x = 32 - width / 2;
    canvas_draw_icon(canvas, x, y + 6 - icon_get_height(icon) / 2, icon);
    canvas_draw_str_aligned(
        canvas, x + icon_get_width(icon) + 3, y + 7, AlignLeft, AlignCenter, label);
    canvas_set_color(canvas, ColorBlack);
}

void subghz_view_transmitter_draw(Canvas* canvas, SubGhzViewTransmitterModel* model) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header: frequency, rule at y = 15, preset on the first body line
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, furi_string_get_cstr(model->frequency_str));
    canvas_draw_line(canvas, 4, 15, 59, 15);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 4, 19, AlignLeft, AlignTop, furi_string_get_cstr(model->preset_str));

    const bool info = model->model_type == SubGhzViewTransmitterModelTypeInfo;
    const int32_t footer_y = model->show_button ? (info ? 101 : 114) : 128;

    // Key data, wrapped to the column
    elements_text_box(
        canvas,
        4,
        29,
        56,
        footer_y - 29 - (model->show_button ? 13 : 0),
        AlignLeft,
        AlignTop,
        furi_string_get_cstr(model->key_str),
        false);

    if(model->show_button) {
        if(model->device_type == SubGhzRadioDeviceTypeInternal) {
            canvas_draw_icon_animation(canvas, 4, footer_y - 13, model->icon_int_ant);
        } else {
            canvas_draw_icon_animation(canvas, 4, footer_y - 13, model->icon_ext_ant);
        }

        if(info) {
            subghz_view_transmitter_pill(canvas, 101, &I_ButtonCenter_7x7, "Send");
            subghz_view_transmitter_pill(canvas, 115, &I_ButtonRight_4x7, "Save");
        } else {
            //default type SubGhzViewTransmitterModelTypeTx
            subghz_view_transmitter_pill(canvas, 115, &I_ButtonCenter_7x7, "Send");
        }
    }
}

bool subghz_view_transmitter_input(InputEvent* event, void* context) {
    furi_assert(context);
    SubGhzViewTransmitter* subghz_transmitter = context;
    bool can_be_sent = false;

    if(event->key == InputKeyBack && event->type == InputTypeShort) {
        with_view_model(
            subghz_transmitter->view,
            SubGhzViewTransmitterModel * model,
            {
                furi_string_reset(model->frequency_str);
                furi_string_reset(model->preset_str);
                furi_string_reset(model->key_str);
                model->show_button = false;
            },
            false);
        return false;
    }

    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        {
            if(model->show_button) {
                can_be_sent = true;
            }
        },
        true);

    if(can_be_sent && event->key == InputKeyOk && event->type == InputTypePress) {
        with_view_model(
            subghz_transmitter->view,
            SubGhzViewTransmitterModel * model,
            {
                icon_animation_start(model->icon_int_ant);
                icon_animation_start(model->icon_ext_ant);
            },
            false);
        subghz_transmitter->callback(
            SubGhzCustomEventViewTransmitterSendStart, subghz_transmitter->context);
        return true;
    } else if(can_be_sent && event->key == InputKeyOk && event->type == InputTypeRelease) {
        with_view_model(
            subghz_transmitter->view,
            SubGhzViewTransmitterModel * model,
            {
                icon_animation_stop(model->icon_int_ant);
                icon_animation_stop(model->icon_ext_ant);
            },
            false);
        subghz_transmitter->callback(
            SubGhzCustomEventViewTransmitterSendStop, subghz_transmitter->context);
        return true;
    } else if(can_be_sent && event->key == InputKeyRight && event->type == InputTypeShort) {
        subghz_transmitter->callback(
            SubGhzCustomEventViewTransmitterSendSave, subghz_transmitter->context);
    }

    return true;
}

void subghz_view_transmitter_enter(void* context) {
    furi_assert(context);
}

void subghz_view_transmitter_exit(void* context) {
    furi_assert(context);
}

SubGhzViewTransmitter* subghz_view_transmitter_alloc(void) {
    SubGhzViewTransmitter* subghz_transmitter = malloc(sizeof(SubGhzViewTransmitter));

    // View allocation and configuration
    subghz_transmitter->view = view_alloc();
    // KineticOS: portrait screen
    view_set_orientation(subghz_transmitter->view, ViewOrientationVertical);
    view_allocate_model(
        subghz_transmitter->view, ViewModelTypeLocking, sizeof(SubGhzViewTransmitterModel));
    view_set_context(subghz_transmitter->view, subghz_transmitter);
    view_set_draw_callback(
        subghz_transmitter->view, (ViewDrawCallback)subghz_view_transmitter_draw);
    view_set_input_callback(subghz_transmitter->view, subghz_view_transmitter_input);
    view_set_enter_callback(subghz_transmitter->view, subghz_view_transmitter_enter);
    view_set_exit_callback(subghz_transmitter->view, subghz_view_transmitter_exit);

    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        {
            model->frequency_str = furi_string_alloc();
            model->preset_str = furi_string_alloc();
            model->key_str = furi_string_alloc();
            model->model_type = SubGhzViewTransmitterModelTypeTx;
            model->icon_int_ant = icon_animation_alloc(&A_SubGhz_Internal_ant);
            view_tie_icon_animation(subghz_transmitter->view, model->icon_int_ant);
            model->icon_ext_ant = icon_animation_alloc(&A_SubGhz_External_ant);
            view_tie_icon_animation(subghz_transmitter->view, model->icon_ext_ant);
        },
        true);
    return subghz_transmitter;
}

void subghz_view_transmitter_free(SubGhzViewTransmitter* subghz_transmitter) {
    furi_assert(subghz_transmitter);

    with_view_model(
        subghz_transmitter->view,
        SubGhzViewTransmitterModel * model,
        {
            furi_string_free(model->frequency_str);
            furi_string_free(model->preset_str);
            furi_string_free(model->key_str);
            icon_animation_free(model->icon_int_ant);
            icon_animation_free(model->icon_ext_ant);
        },
        true);
    view_free(subghz_transmitter->view);
    free(subghz_transmitter);
}

View* subghz_view_transmitter_get_view(SubGhzViewTransmitter* subghz_transmitter) {
    furi_assert(subghz_transmitter);
    return subghz_transmitter->view;
}
