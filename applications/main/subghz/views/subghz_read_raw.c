#include "subghz_read_raw.h"

#include <furi.h>
#include <furi_hal.h>
#include <input/input.h>
#include <gui/elements.h>

#include <assets_icons.h>

#define TAG "SubGhzReadRaw"

#define SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE 100

struct SubGhzReadRAW {
    View* view;
    SubGhzReadRAWCallback callback;
    void* context;
};

typedef struct {
    FuriString* frequency_str;
    FuriString* preset_str;
    FuriString* sample_write;
    FuriString* file_name;
    uint8_t* rssi_history;
    uint8_t rssi_curret;
    bool rssi_history_end;
    uint8_t ind_write;
    uint8_t ind_sin;
    SubGhzReadRAWStatus status;
    float raw_threshold_rssi;
    SubGhzRadioDeviceType device_type;
} SubGhzReadRAWModel;

void subghz_read_raw_set_callback(
    SubGhzReadRAW* subghz_read_raw,
    SubGhzReadRAWCallback callback,
    void* context) {
    furi_assert(subghz_read_raw);
    furi_assert(callback);
    subghz_read_raw->callback = callback;
    subghz_read_raw->context = context;
}

void subghz_read_raw_add_data_statusbar(
    SubGhzReadRAW* instance,
    const char* frequency_str,
    const char* preset_str) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            furi_string_set(model->frequency_str, frequency_str);
            furi_string_set(model->preset_str, preset_str);
        },
        true);
}

void subghz_read_raw_set_radio_device_type(
    SubGhzReadRAW* instance,
    SubGhzRadioDeviceType device_type) {
    furi_assert(instance);
    with_view_model(
        instance->view, SubGhzReadRAWModel * model, { model->device_type = device_type; }, true);
}

void subghz_read_raw_add_data_rssi(SubGhzReadRAW* instance, float rssi, bool trace) {
    furi_assert(instance);
    uint8_t u_rssi = 0;

    if(rssi < SUBGHZ_RAW_THRESHOLD_MIN) {
        u_rssi = 0;
    } else {
        u_rssi = (uint8_t)((rssi - SUBGHZ_RAW_THRESHOLD_MIN) / 2.7f);
    }

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            model->rssi_curret = u_rssi;
            if(trace) {
                model->rssi_history[model->ind_write++] = u_rssi;
            } else {
                model->rssi_history[model->ind_write] = u_rssi;
            }

            if(model->ind_write > SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE) {
                model->rssi_history_end = true;
                model->ind_write = 0;
            }
        },
        true);
}

void subghz_read_raw_update_sample_write(SubGhzReadRAW* instance, size_t sample) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        { furi_string_printf(model->sample_write, "%zu spl.", sample); },
        false);
}

void subghz_read_raw_stop_send(SubGhzReadRAW* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            switch(model->status) {
            case SubGhzReadRAWStatusTXRepeat:
            case SubGhzReadRAWStatusLoadKeyTXRepeat:
                instance->callback(SubGhzCustomEventViewReadRAWSendStart, instance->context);
                break;
            case SubGhzReadRAWStatusTX:
                model->status = SubGhzReadRAWStatusIDLE;
                break;
            case SubGhzReadRAWStatusLoadKeyTX:
                model->status = SubGhzReadRAWStatusLoadKeyIDLE;
                break;

            default:
                FURI_LOG_W(TAG, "unknown status");
                model->status = SubGhzReadRAWStatusIDLE;
                break;
            }
        },
        true);
}

void subghz_read_raw_update_sin(SubGhzReadRAW* instance) {
    furi_assert(instance);
    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            if(model->ind_sin++ > 62) {
                model->ind_sin = 0;
            }
        },
        true);
}

static int8_t subghz_read_raw_tab_sin(uint8_t x) {
    const uint8_t tab_sin[64] = {0,   3,   6,   9,   12,  16,  19,  22,  25,  28,  31,  34,  37,
                                 40,  43,  46,  49,  51,  54,  57,  60,  63,  65,  68,  71,  73,
                                 76,  78,  81,  83,  85,  88,  90,  92,  94,  96,  98,  100, 102,
                                 104, 106, 107, 109, 111, 112, 113, 115, 116, 117, 118, 120, 121,
                                 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127};

    int8_t r = tab_sin[((x & 0x40) ? -x - 1 : x) & 0x3f];
    if(x & 0x80) return -r;
    return r;
}

// KineticOS portrait layout (64 x 128, Kinetic UI Kit). The RSSI history
// (100 samples) is compressed 2:1 into a 56 px wide graph box.
#define SUBGHZ_RAW_GRAPH_X      (3)
#define SUBGHZ_RAW_GRAPH_W      (56)
#define SUBGHZ_RAW_GRAPH_TOP    (28)
#define SUBGHZ_RAW_GRAPH_BOTTOM (62)
#define SUBGHZ_RAW_GRAPH_RIGHT  (SUBGHZ_RAW_GRAPH_X + SUBGHZ_RAW_GRAPH_W + 1)

static int32_t subghz_read_raw_graph_x(int32_t index) {
    return SUBGHZ_RAW_GRAPH_X + index * SUBGHZ_RAW_GRAPH_W / SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE;
}

static void subghz_read_raw_draw_bar(Canvas* canvas, int32_t index, uint8_t value) {
    const int32_t x = subghz_read_raw_graph_x(index);
    const int32_t max_h = SUBGHZ_RAW_GRAPH_BOTTOM - SUBGHZ_RAW_GRAPH_TOP - 1;
    const int32_t h = value > max_h ? max_h : value;
    canvas_draw_line(canvas, x, SUBGHZ_RAW_GRAPH_BOTTOM, x, SUBGHZ_RAW_GRAPH_BOTTOM - h);
}

void subghz_read_raw_draw_sin(Canvas* canvas, SubGhzReadRAWModel* model) {
#define SUBGHZ_RAW_SIN_AMPLITUDE 11
    const int32_t mid = (SUBGHZ_RAW_GRAPH_TOP + SUBGHZ_RAW_GRAPH_BOTTOM) / 2;
    for(int i = SUBGHZ_RAW_GRAPH_W; i > 0; i--) {
        canvas_draw_line(
            canvas,
            SUBGHZ_RAW_GRAPH_X + i - 1,
            mid - subghz_read_raw_tab_sin(i + model->ind_sin * 16) / SUBGHZ_RAW_SIN_AMPLITUDE,
            SUBGHZ_RAW_GRAPH_X + i,
            mid + subghz_read_raw_tab_sin((i + model->ind_sin * 16 + 1) * 2) /
                      SUBGHZ_RAW_SIN_AMPLITUDE);
    }
}

void subghz_read_raw_draw_scale(Canvas* canvas, SubGhzReadRAWModel* model) {
    // Tick every 15 samples, scrolling with the history once it wraps
    const int32_t shift = model->rssi_history_end ? model->ind_write % 15 : 0;
    for(int32_t i = SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE - shift; i > 0; i -= 15) {
        const int32_t x = subghz_read_raw_graph_x(i);
        canvas_draw_line(canvas, x, SUBGHZ_RAW_GRAPH_TOP, x, SUBGHZ_RAW_GRAPH_TOP + 3);
    }
}

void subghz_read_raw_draw_rssi(Canvas* canvas, SubGhzReadRAWModel* model) {
    int32_t cursor = 0;
    if(model->rssi_history_end == false) {
        for(int i = model->ind_write; i >= 0; i--) {
            subghz_read_raw_draw_bar(canvas, i, model->rssi_history[i]);
        }
        subghz_read_raw_draw_bar(canvas, model->ind_write + 1, model->rssi_curret);
        cursor = model->ind_write;
    } else {
        const int base = SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE - model->ind_write;
        for(int i = SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE - 1; i > 0; i--) {
            int ind = i - base;
            if(ind < 0) ind += SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE;
            subghz_read_raw_draw_bar(canvas, i, model->rssi_history[ind]);
        }
        subghz_read_raw_draw_bar(
            canvas, SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE - 1, model->rssi_curret);
        cursor = SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE;
    }

    // Write cursor: dashed line with a small marker on top
    if(cursor > 3) {
        const int32_t x = subghz_read_raw_graph_x(cursor);
        for(int32_t y = SUBGHZ_RAW_GRAPH_TOP + 1; y < SUBGHZ_RAW_GRAPH_BOTTOM; y += 4) {
            canvas_draw_line(canvas, x, y, x, y + 1);
        }
        canvas_draw_line(canvas, x - 1, SUBGHZ_RAW_GRAPH_TOP - 1, x + 1, SUBGHZ_RAW_GRAPH_TOP - 1);
    }
}

void subghz_read_raw_draw_threshold_rssi(Canvas* canvas, SubGhzReadRAWModel* model) {
    if(model->raw_threshold_rssi <= SUBGHZ_RAW_THRESHOLD_MIN) return;

    const int32_t offset =
        (int32_t)((model->raw_threshold_rssi - SUBGHZ_RAW_THRESHOLD_MIN) / 2.7f);
    int32_t y = SUBGHZ_RAW_GRAPH_BOTTOM - offset;
    if(y <= SUBGHZ_RAW_GRAPH_TOP) y = SUBGHZ_RAW_GRAPH_TOP + 1;
    for(int32_t x = SUBGHZ_RAW_GRAPH_X; x < SUBGHZ_RAW_GRAPH_RIGHT; x += 6) {
        canvas_draw_line(canvas, x, y, x + 2, y);
    }
}

typedef enum {
    SubGhzReadRawPillLeft,
    SubGhzReadRawPillCenter,
    SubGhzReadRawPillRight,
} SubGhzReadRawPill;

static void
    subghz_read_raw_draw_pill(Canvas* canvas, int32_t y, SubGhzReadRawPill kind, const char* label) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 2, y, 60, 12, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    if(kind == SubGhzReadRawPillLeft) {
        canvas_draw_icon(canvas, 6, y + 3, &I_ButtonLeft_4x7);
        canvas_draw_str_aligned(canvas, 14, y + 7, AlignLeft, AlignCenter, label);
    } else if(kind == SubGhzReadRawPillRight) {
        canvas_draw_icon(canvas, 54, y + 3, &I_ButtonRight_4x7);
        canvas_draw_str_aligned(canvas, 50, y + 7, AlignRight, AlignCenter, label);
    } else {
        const int32_t width = canvas_string_width(canvas, label) + 10;
        const int32_t x = 32 - width / 2;
        canvas_draw_icon(canvas, x, y + 3, &I_ButtonCenter_7x7);
        canvas_draw_str_aligned(canvas, x + 10, y + 7, AlignLeft, AlignCenter, label);
    }
    canvas_set_color(canvas, ColorBlack);
}

/** Stack the pills from the bottom edge (left, center, right order) */
static void subghz_read_raw_draw_pills(
    Canvas* canvas,
    const char* left,
    const char* center,
    const char* right) {
    const char* labels[3] = {left, center, right};
    int32_t count = 0;
    for(size_t i = 0; i < 3; i++) {
        if(labels[i]) count++;
    }
    int32_t y = 128 - count * 13 + 1;
    for(size_t i = 0; i < 3; i++) {
        if(!labels[i]) continue;
        subghz_read_raw_draw_pill(canvas, y, (SubGhzReadRawPill)i, labels[i]);
        y += 13;
    }
}

void subghz_read_raw_draw(Canvas* canvas, SubGhzReadRAWModel* model) {
    uint8_t graphics_mode = 1;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header: frequency + antenna, rule at y = 15
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, furi_string_get_cstr(model->frequency_str));
    if(model->device_type == SubGhzRadioDeviceTypeInternal) {
        canvas_draw_icon(canvas, 51, 2, &I_Internal_ant_1_9x11);
    } else {
        canvas_draw_icon(canvas, 51, 2, &I_External_ant_1_9x11);
    }
    canvas_draw_line(canvas, 4, 15, 59, 15);

    // Preset and sample count
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 4, 18, AlignLeft, AlignTop, furi_string_get_cstr(model->preset_str));
    canvas_draw_str_aligned(
        canvas, 59, 18, AlignRight, AlignTop, furi_string_get_cstr(model->sample_write));

    // Graph box
    canvas_draw_line(
        canvas, SUBGHZ_RAW_GRAPH_X - 1, SUBGHZ_RAW_GRAPH_TOP, SUBGHZ_RAW_GRAPH_RIGHT, SUBGHZ_RAW_GRAPH_TOP);
    canvas_draw_line(
        canvas,
        SUBGHZ_RAW_GRAPH_X - 1,
        SUBGHZ_RAW_GRAPH_BOTTOM,
        SUBGHZ_RAW_GRAPH_RIGHT,
        SUBGHZ_RAW_GRAPH_BOTTOM);
    canvas_draw_line(
        canvas,
        SUBGHZ_RAW_GRAPH_RIGHT,
        SUBGHZ_RAW_GRAPH_TOP,
        SUBGHZ_RAW_GRAPH_RIGHT,
        SUBGHZ_RAW_GRAPH_BOTTOM);

    switch(model->status) {
    case SubGhzReadRAWStatusIDLE:
        subghz_read_raw_draw_pills(canvas, "Erase", "Send", "Save");
        break;
    case SubGhzReadRAWStatusLoadKeyIDLE:
        subghz_read_raw_draw_pills(canvas, "New", "Send", "More");
        elements_text_box(
            canvas,
            4,
            73,
            56,
            15,
            AlignCenter,
            AlignCenter,
            furi_string_get_cstr(model->file_name),
            true);
        break;

    case SubGhzReadRAWStatusTX:
    case SubGhzReadRAWStatusTXRepeat:
    case SubGhzReadRAWStatusLoadKeyTX:
    case SubGhzReadRAWStatusLoadKeyTXRepeat:
        graphics_mode = 0;
        subghz_read_raw_draw_pills(canvas, NULL, "Repeat", NULL);
        break;

    case SubGhzReadRAWStatusStart:
        subghz_read_raw_draw_pills(canvas, "Config", "REC", NULL);
        break;

    default:
        subghz_read_raw_draw_pills(canvas, NULL, "Stop", NULL);
        break;
    }

    if(graphics_mode == 0) {
        subghz_read_raw_draw_sin(canvas, model);
    } else {
        subghz_read_raw_draw_rssi(canvas, model);
        subghz_read_raw_draw_scale(canvas, model);
        subghz_read_raw_draw_threshold_rssi(canvas, model);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 4, SUBGHZ_RAW_GRAPH_BOTTOM + 2, AlignLeft, AlignTop, "RSSI");
    }
}

bool subghz_read_raw_input(InputEvent* event, void* context) {
    furi_assert(context);
    SubGhzReadRAW* instance = context;

    if((event->key == InputKeyOk) &&
       (event->type == InputTypeLong || event->type == InputTypeRepeat)) {
        //we check that if we hold the transfer button,
        //further check of events is not needed, we exit
        return false;
    } else if(event->key == InputKeyOk && event->type == InputTypePress) {
        uint8_t ret = false;
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                switch(model->status) {
                case SubGhzReadRAWStatusIDLE:
                    // Start TX
                    instance->callback(SubGhzCustomEventViewReadRAWSendStart, instance->context);
                    model->status = SubGhzReadRAWStatusTXRepeat;
                    ret = true;
                    break;
                case SubGhzReadRAWStatusTX:
                    // Start TXRepeat
                    model->status = SubGhzReadRAWStatusTXRepeat;
                    break;
                case SubGhzReadRAWStatusLoadKeyIDLE:
                    // Start Load Key TX
                    instance->callback(SubGhzCustomEventViewReadRAWSendStart, instance->context);
                    model->status = SubGhzReadRAWStatusLoadKeyTXRepeat;
                    ret = true;
                    break;
                case SubGhzReadRAWStatusLoadKeyTX:
                    // Start Load Key TXRepeat
                    model->status = SubGhzReadRAWStatusLoadKeyTXRepeat;
                    break;

                default:
                    break;
                }
            },
            ret);
    } else if(event->key == InputKeyOk && event->type == InputTypeRelease) {
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                if(model->status == SubGhzReadRAWStatusTXRepeat) {
                    // Stop repeat TX
                    model->status = SubGhzReadRAWStatusTX;
                } else if(model->status == SubGhzReadRAWStatusLoadKeyTXRepeat) {
                    // Stop repeat TX
                    model->status = SubGhzReadRAWStatusLoadKeyTX;
                }
            },
            false);
    } else if(event->key == InputKeyBack && event->type == InputTypeShort) {
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                switch(model->status) {
                case SubGhzReadRAWStatusREC:
                    //Stop REC
                    instance->callback(SubGhzCustomEventViewReadRAWIDLE, instance->context);
                    model->status = SubGhzReadRAWStatusIDLE;
                    break;
                case SubGhzReadRAWStatusLoadKeyTX:
                    //Stop TxRx
                    instance->callback(SubGhzCustomEventViewReadRAWTXRXStop, instance->context);
                    model->status = SubGhzReadRAWStatusLoadKeyIDLE;
                    break;
                case SubGhzReadRAWStatusTX:
                    //Stop TxRx
                    instance->callback(SubGhzCustomEventViewReadRAWTXRXStop, instance->context);
                    model->status = SubGhzReadRAWStatusIDLE;
                    break;
                case SubGhzReadRAWStatusLoadKeyIDLE:
                    //Exit
                    instance->callback(SubGhzCustomEventViewReadRAWBack, instance->context);
                    break;

                default:
                    //Exit
                    instance->callback(SubGhzCustomEventViewReadRAWBack, instance->context);
                    break;
                }
            },
            true);
    } else if(event->key == InputKeyLeft && event->type == InputTypeShort) {
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                if(model->status == SubGhzReadRAWStatusStart) {
                    //Config
                    instance->callback(SubGhzCustomEventViewReadRAWConfig, instance->context);
                } else if(
                    (model->status == SubGhzReadRAWStatusIDLE) ||
                    (model->status == SubGhzReadRAWStatusLoadKeyIDLE)) {
                    //Erase
                    model->status = SubGhzReadRAWStatusStart;
                    model->rssi_history_end = false;
                    model->ind_write = 0;
                    furi_string_set(model->sample_write, "0 spl.");
                    furi_string_reset(model->file_name);
                    instance->callback(SubGhzCustomEventViewReadRAWErase, instance->context);
                }
            },
            true);
    } else if(event->key == InputKeyRight && event->type == InputTypeShort) {
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                if(model->status == SubGhzReadRAWStatusIDLE) {
                    //Save
                    instance->callback(SubGhzCustomEventViewReadRAWSave, instance->context);
                } else if(model->status == SubGhzReadRAWStatusLoadKeyIDLE) {
                    //More
                    instance->callback(SubGhzCustomEventViewReadRAWMore, instance->context);
                }
            },
            true);
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                if(model->status == SubGhzReadRAWStatusStart) {
                    //Record
                    instance->callback(SubGhzCustomEventViewReadRAWREC, instance->context);
                    model->status = SubGhzReadRAWStatusREC;
                    model->ind_write = 0;
                    model->rssi_history_end = false;
                } else if(model->status == SubGhzReadRAWStatusREC) {
                    //Stop
                    instance->callback(SubGhzCustomEventViewReadRAWIDLE, instance->context);
                    model->status = SubGhzReadRAWStatusIDLE;
                }
            },
            true);
    }
    return true;
}

void subghz_read_raw_set_status(
    SubGhzReadRAW* instance,
    SubGhzReadRAWStatus status,
    const char* file_name,
    float raw_threshold_rssi) {
    furi_assert(instance);

    switch(status) {
    case SubGhzReadRAWStatusStart:
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                model->status = SubGhzReadRAWStatusStart;
                model->rssi_history_end = false;
                model->ind_write = 0;
                furi_string_reset(model->file_name);
                furi_string_set(model->sample_write, "0 spl.");
                model->raw_threshold_rssi = raw_threshold_rssi;
            },
            true);
        break;
    case SubGhzReadRAWStatusIDLE:
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            { model->status = SubGhzReadRAWStatusIDLE; },
            true);
        break;
    case SubGhzReadRAWStatusLoadKeyTX:
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                model->status = SubGhzReadRAWStatusLoadKeyIDLE;
                model->rssi_history_end = false;
                model->ind_write = 0;
                furi_string_set(model->file_name, file_name);
                furi_string_set(model->sample_write, "RAW");
            },
            true);
        break;
    case SubGhzReadRAWStatusSaveKey:
        with_view_model(
            instance->view,
            SubGhzReadRAWModel * model,
            {
                model->status = SubGhzReadRAWStatusLoadKeyIDLE;
                if(!model->ind_write) {
                    furi_string_set(model->file_name, file_name);
                    furi_string_set(model->sample_write, "RAW");
                } else {
                    furi_string_reset(model->file_name);
                }
            },
            true);
        break;

    default:
        FURI_LOG_W(TAG, "unknown status");
        break;
    }
}

void subghz_read_raw_enter(void* context) {
    furi_assert(context);
    //SubGhzReadRAW* instance = context;
}

void subghz_read_raw_exit(void* context) {
    furi_assert(context);
    SubGhzReadRAW* instance = context;

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            if(model->status != SubGhzReadRAWStatusIDLE &&
               model->status != SubGhzReadRAWStatusStart &&
               model->status != SubGhzReadRAWStatusLoadKeyIDLE) {
                instance->callback(SubGhzCustomEventViewReadRAWIDLE, instance->context);
                model->status = SubGhzReadRAWStatusStart;
            }
        },
        true);
}

SubGhzReadRAW* subghz_read_raw_alloc(void) {
    SubGhzReadRAW* instance = malloc(sizeof(SubGhzReadRAW));

    // View allocation and configuration
    instance->view = view_alloc();
    // KineticOS: portrait screen
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(SubGhzReadRAWModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, (ViewDrawCallback)subghz_read_raw_draw);
    view_set_input_callback(instance->view, subghz_read_raw_input);
    view_set_enter_callback(instance->view, subghz_read_raw_enter);
    view_set_exit_callback(instance->view, subghz_read_raw_exit);

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            model->frequency_str = furi_string_alloc();
            model->preset_str = furi_string_alloc();
            model->sample_write = furi_string_alloc();
            model->file_name = furi_string_alloc();
            model->rssi_history = malloc(SUBGHZ_READ_RAW_RSSI_HISTORY_SIZE * sizeof(uint8_t));
            model->raw_threshold_rssi = -127.0f;
        },
        true);

    return instance;
}

void subghz_read_raw_free(SubGhzReadRAW* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        SubGhzReadRAWModel * model,
        {
            furi_string_free(model->frequency_str);
            furi_string_free(model->preset_str);
            furi_string_free(model->sample_write);
            furi_string_free(model->file_name);
            free(model->rssi_history);
        },
        true);
    view_free(instance->view);
    free(instance);
}

View* subghz_read_raw_get_view(SubGhzReadRAW* instance) {
    furi_assert(instance);
    return instance->view;
}
