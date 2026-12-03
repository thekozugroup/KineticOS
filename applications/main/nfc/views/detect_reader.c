#include "detect_reader.h"
#include <assets_icons.h>
#include <gui/elements.h>

#define DETECT_READER_UID_MAX_LEN (10)

struct DetectReader {
    View* view;
    DetectReaderDoneCallback callback;
    void* context;
};

typedef struct {
    uint16_t nonces;
    uint16_t nonces_max;
    DetectReaderState state;
    FuriString* uid_str;
} DetectReaderViewModel;

// KineticOS portrait layout (64 x 128, Kinetic UI Kit): title + rule,
// instruction, tag icon, state + nonce count, Done pill in the footer.
static void detect_reader_draw_callback(Canvas* canvas, void* model) {
    DetectReaderViewModel* m = model;
    char text[32] = {};

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "MFKey32");
    canvas_draw_line(canvas, 4, 15, 59, 15);

    // Instruction
    const char* hint = NULL;
    if(m->state == DetectReaderStateStart) {
        hint = "Touch the\nreader";
    } else if(m->state == DetectReaderStateReaderDetected) {
        hint = "Move away\nfrom reader";
    } else if(m->state == DetectReaderStateReaderLost) {
        hint = "Touch the\nreader again";
    } else {
        hint = "All nonces\ncollected";
    }
    canvas_set_font(canvas, FontSecondary);
    elements_multiline_text_aligned(canvas, 32, 20, AlignCenter, AlignTop, hint);

    // Icon
    if(m->state == DetectReaderStateDone) {
        canvas_draw_icon(canvas, 22, 45, &I_check_big_20x17);
    } else {
        canvas_draw_icon(canvas, 20, 42, &I_KineticTagCard_24x24);
    }

    // State and nonce count
    canvas_set_font(canvas, FontPrimary);
    const char* state = "Collecting";
    if(m->state == DetectReaderStateStart) {
        state = "Emulating";
    } else if(m->state == DetectReaderStateDone) {
        state = "Completed";
    }
    canvas_draw_str_aligned(canvas, 32, 70, AlignCenter, AlignTop, state);

    canvas_set_font(canvas, FontSecondary);
    if(m->state == DetectReaderStateStart) {
        canvas_draw_str_aligned(canvas, 32, 82, AlignCenter, AlignTop, "MIFARE");
    } else {
        snprintf(text, sizeof(text), "Nonces %d/%d", m->nonces, m->nonces_max);
        canvas_draw_str_aligned(canvas, 32, 82, AlignCenter, AlignTop, text);
    }

    if(m->state == DetectReaderStateStart && furi_string_size(m->uid_str)) {
        FuriString* uid = furi_string_alloc_set(m->uid_str);
        elements_string_fit_width(canvas, uid, 56);
        canvas_draw_str_aligned(canvas, 32, 94, AlignCenter, AlignTop, furi_string_get_cstr(uid));
        furi_string_free(uid);
    }

    // Footer: Done pill
    if(m->nonces > 0) {
        canvas_draw_rbox(canvas, 2, 115, 60, 12, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_icon(canvas, 19, 118, &I_ButtonCenter_7x7);
        canvas_draw_str_aligned(canvas, 29, 121, AlignLeft, AlignCenter, "Done");
        canvas_set_color(canvas, ColorBlack);
    }
}

static bool detect_reader_input_callback(InputEvent* event, void* context) {
    DetectReader* detect_reader = context;
    furi_assert(detect_reader->callback);
    bool consumed = false;

    uint8_t nonces = 0;
    with_view_model(
        detect_reader->view, DetectReaderViewModel * model, { nonces = model->nonces; }, false);

    if(event->type == InputTypeShort) {
        if(event->key == InputKeyOk) {
            if(nonces > 0) {
                detect_reader->callback(detect_reader->context);
                consumed = true;
            }
        }
    }

    return consumed;
}

DetectReader* detect_reader_alloc(void) {
    DetectReader* detect_reader = malloc(sizeof(DetectReader));
    detect_reader->view = view_alloc();
    // KineticOS: portrait screen
    view_set_orientation(detect_reader->view, ViewOrientationVertical);
    view_allocate_model(detect_reader->view, ViewModelTypeLocking, sizeof(DetectReaderViewModel));
    view_set_draw_callback(detect_reader->view, detect_reader_draw_callback);
    view_set_input_callback(detect_reader->view, detect_reader_input_callback);
    view_set_context(detect_reader->view, detect_reader);

    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        { model->uid_str = furi_string_alloc(); },
        false);

    return detect_reader;
}

void detect_reader_free(DetectReader* detect_reader) {
    furi_assert(detect_reader);

    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        { furi_string_free(model->uid_str); },
        false);

    view_free(detect_reader->view);
    free(detect_reader);
}

void detect_reader_reset(DetectReader* detect_reader) {
    furi_assert(detect_reader);

    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        {
            model->nonces = 0;
            model->nonces_max = 0;
            model->state = DetectReaderStateStart;
            furi_string_reset(model->uid_str);
        },
        false);
}

View* detect_reader_get_view(DetectReader* detect_reader) {
    furi_assert(detect_reader);

    return detect_reader->view;
}

void detect_reader_set_callback(
    DetectReader* detect_reader,
    DetectReaderDoneCallback callback,
    void* context) {
    furi_assert(detect_reader);
    furi_assert(callback);

    detect_reader->callback = callback;
    detect_reader->context = context;
}

void detect_reader_set_nonces_max(DetectReader* detect_reader, uint16_t nonces_max) {
    furi_assert(detect_reader);

    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        { model->nonces_max = nonces_max; },
        false);
}

void detect_reader_set_nonces_collected(DetectReader* detect_reader, uint16_t nonces_collected) {
    furi_assert(detect_reader);

    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        {
            model->nonces = nonces_collected;
            model->state = DetectReaderStateReaderDetected;
        },
        false);
}

void detect_reader_set_state(DetectReader* detect_reader, DetectReaderState state) {
    furi_assert(detect_reader);
    with_view_model(
        detect_reader->view, DetectReaderViewModel * model, { model->state = state; }, true);
}

void detect_reader_set_uid(DetectReader* detect_reader, uint8_t* uid, uint8_t uid_len) {
    furi_assert(detect_reader);
    furi_assert(uid);
    furi_assert(uid_len < DETECT_READER_UID_MAX_LEN);
    with_view_model(
        detect_reader->view,
        DetectReaderViewModel * model,
        {
            furi_string_set_str(model->uid_str, "UID:");
            for(size_t i = 0; i < uid_len; i++) {
                furi_string_cat_printf(model->uid_str, " %02X", uid[i]);
            }
        },
        true);
}
