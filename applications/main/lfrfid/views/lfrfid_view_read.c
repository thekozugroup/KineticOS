#include "lfrfid_view_read.h"
#include <gui/elements.h>
#include <assets_icons.h>

#define TEMP_STR_LEN 128

#define LFRFID_READ_MARGIN      4
#define LFRFID_READ_COLUMN      56
#define LFRFID_READ_CHIP_Y      21
#define LFRFID_READ_CHIP_HEIGHT 15
#define LFRFID_READ_CHIP_PAD    8
#define LFRFID_READ_ICON_X      20
#define LFRFID_READ_ICON_Y      46
#define LFRFID_READ_ICON_SIZE   24
#define LFRFID_READ_TEXT_Y      78
#define LFRFID_READ_ANIM_MS     150

struct LfRfidReadView {
    View* view;
    FuriTimer* anim_timer;
    LfRfidReadViewOkCallback ok_callback;
    void* ok_context;
};

typedef struct {
    IconAnimation* icon;
    LfRfidReadViewMode read_mode;
    bool sense_near;
    bool sense_card;
    uint32_t frame;
} LfRfidReadViewModel;

static LfRfidReadSense lfrfid_view_read_model_sense(const LfRfidReadViewModel* model) {
    if(model->sense_card) return LfRfidReadSenseCard;
    if(model->sense_near) return LfRfidReadSenseNear;
    return LfRfidReadSenseIdle;
}

static void lfrfid_view_read_draw_arcs(Canvas* canvas, uint32_t count) {
    // Signal arcs either side of the card, growing outwards
    const int32_t center_y = LFRFID_READ_ICON_Y + LFRFID_READ_ICON_SIZE / 2;
    for(uint32_t k = 0; k < count && k < 3; k++) {
        const int32_t half = 3 + 2 * (int32_t)k;
        const int32_t left = LFRFID_READ_ICON_X - 3 - 3 * (int32_t)k;
        const int32_t right = LFRFID_READ_ICON_X + LFRFID_READ_ICON_SIZE + 2 + 3 * (int32_t)k;

        canvas_draw_line(canvas, left, center_y - half + 1, left, center_y + half - 2);
        canvas_draw_dot(canvas, left + 1, center_y - half);
        canvas_draw_dot(canvas, left + 1, center_y + half - 1);

        canvas_draw_line(canvas, right, center_y - half + 1, right, center_y + half - 2);
        canvas_draw_dot(canvas, right - 1, center_y - half);
        canvas_draw_dot(canvas, right - 1, center_y + half - 1);
    }
}

static void lfrfid_view_read_draw_portrait(Canvas* canvas, LfRfidReadViewModel* model) {
    const int32_t center = canvas_width(canvas) / 2;
    const LfRfidReadSense sense = lfrfid_view_read_model_sense(model);

    // Header + 1px rule
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, LFRFID_READ_MARGIN, 4, AlignLeft, AlignTop, "Read");
    canvas_draw_line(
        canvas, LFRFID_READ_MARGIN, 15, LFRFID_READ_MARGIN + LFRFID_READ_COLUMN - 1, 15);

    // Live chip: outlined ASK/PSK while searching, filled once the coil senses a tag
    const bool psk = model->read_mode == LfRfidReadPsk || model->read_mode == LfRfidReadPskOnly;
    const char* label = psk ? "PSK" : "ASK";
    if(sense == LfRfidReadSenseCard) {
        label = "Reading!";
    } else if(sense == LfRfidReadSenseNear) {
        label = "Sensing";
    }

    canvas_set_font(canvas, FontSecondary);
    const int32_t chip_w = (int32_t)canvas_string_width(canvas, label) + 2 * LFRFID_READ_CHIP_PAD;
    const int32_t chip_x = center - chip_w / 2;
    if(sense == LfRfidReadSenseIdle) {
        canvas_draw_frame(canvas, chip_x, LFRFID_READ_CHIP_Y, chip_w, LFRFID_READ_CHIP_HEIGHT);
        canvas_draw_str_aligned(
            canvas, center, LFRFID_READ_CHIP_Y + 4, AlignCenter, AlignTop, label);

        // Heartbeat dot beside the chip: the reader is alive and searching
        if((model->frame / 3) % 2 == 0) {
            canvas_draw_box(
                canvas,
                chip_x + chip_w + 4,
                LFRFID_READ_CHIP_Y + LFRFID_READ_CHIP_HEIGHT / 2 - 1,
                3,
                3);
        }
    } else {
        canvas_draw_box(canvas, chip_x, LFRFID_READ_CHIP_Y, chip_w, LFRFID_READ_CHIP_HEIGHT);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(
            canvas, center, LFRFID_READ_CHIP_Y + 4, AlignCenter, AlignTop, label);
        canvas_set_color(canvas, ColorBlack);
    }

    // Card with pulse arcs while a tag is near
    canvas_draw_icon(canvas, LFRFID_READ_ICON_X, LFRFID_READ_ICON_Y, &I_KineticTagCard_24x24);
    if(sense == LfRfidReadSenseNear) {
        lfrfid_view_read_draw_arcs(canvas, model->frame % 4);
    } else if(sense == LfRfidReadSenseCard) {
        lfrfid_view_read_draw_arcs(canvas, (model->frame % 2) ? 3 : 2);
    }

    const char* line_1 = "Hold card to";
    const char* line_2 = "Flipper's back";
    if(sense == LfRfidReadSenseCard) {
        line_1 = "Reading...";
        line_2 = "Don't move";
    } else if(sense == LfRfidReadSenseNear) {
        line_1 = "Tag nearby";
        line_2 = "Hold it still";
    }
    canvas_draw_str_aligned(canvas, center, LFRFID_READ_TEXT_Y, AlignCenter, AlignTop, line_1);
    canvas_draw_str_aligned(
        canvas, center, LFRFID_READ_TEXT_Y + 10, AlignCenter, AlignTop, line_2);

    // Subtle hint + footer (center: open Saved, right: cancel)
    canvas_draw_str_aligned(canvas, center, 103, AlignCenter, AlignTop, "OK Saved");
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionCancel_12x12);
}

static void lfrfid_view_read_draw_callback(Canvas* canvas, void* _model) {
    LfRfidReadViewModel* model = _model;
    canvas_set_color(canvas, ColorBlack);

    if(canvas_width(canvas) < canvas_height(canvas)) {
        lfrfid_view_read_draw_portrait(canvas, model);
        return;
    }

    canvas_draw_icon(canvas, 0, 8, &I_NFC_manual_60x50);

    canvas_set_font(canvas, FontPrimary);

    if(model->read_mode == LfRfidReadAsk) {
        canvas_draw_str(canvas, 70, 16, "Reading 1/2");

        canvas_draw_str(canvas, 77, 29, "ASK");
        canvas_draw_icon(canvas, 70, 22, &I_ButtonRight_4x7);
        canvas_draw_icon_animation(canvas, 102, 21, model->icon);

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 77, 43, "PSK");
    } else if(model->read_mode == LfRfidReadPsk) {
        canvas_draw_str(canvas, 70, 16, "Reading 2/2");

        canvas_draw_str(canvas, 77, 43, "PSK");
        canvas_draw_icon(canvas, 70, 36, &I_ButtonRight_4x7);
        canvas_draw_icon_animation(canvas, 102, 35, model->icon);

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 77, 29, "ASK");
    } else {
        canvas_draw_str(canvas, 72, 16, "Reading");

        if(model->read_mode == LfRfidReadAskOnly) {
            canvas_draw_str(canvas, 77, 35, "ASK");
        } else {
            canvas_draw_str(canvas, 77, 35, "PSK");
        }
        canvas_draw_icon_animation(canvas, 102, 27, model->icon);
    }

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 61, 56, "Don't move card");
}

static void lfrfid_view_read_anim_callback(void* context) {
    LfRfidReadView* read_view = context;
    with_view_model(read_view->view, LfRfidReadViewModel * model, { model->frame++; }, true);
}

void lfrfid_view_read_enter(void* context) {
    LfRfidReadView* read_view = context;
    with_view_model(
        read_view->view, LfRfidReadViewModel * model, { icon_animation_start(model->icon); }, true);
    furi_timer_start(read_view->anim_timer, furi_ms_to_ticks(LFRFID_READ_ANIM_MS));
}

void lfrfid_view_read_exit(void* context) {
    LfRfidReadView* read_view = context;
    furi_timer_stop(read_view->anim_timer);
    with_view_model(
        read_view->view, LfRfidReadViewModel * model, { icon_animation_stop(model->icon); }, false);
}

static bool lfrfid_view_read_input_callback(InputEvent* event, void* context) {
    LfRfidReadView* read_view = context;
    if(read_view->ok_callback && event->key == InputKeyOk) {
        if(event->type == InputTypeShort) {
            read_view->ok_callback(read_view->ok_context);
        }
        return true;
    }
    return false;
}

LfRfidReadView* lfrfid_view_read_alloc(void) {
    LfRfidReadView* read_view = malloc(sizeof(LfRfidReadView));
    read_view->view = view_alloc();
    read_view->ok_callback = NULL;
    read_view->ok_context = NULL;
    read_view->anim_timer =
        furi_timer_alloc(lfrfid_view_read_anim_callback, FuriTimerTypePeriodic, read_view);
    view_set_context(read_view->view, read_view);
    view_allocate_model(read_view->view, ViewModelTypeLocking, sizeof(LfRfidReadViewModel));

    with_view_model(
        read_view->view,
        LfRfidReadViewModel * model,
        {
            model->icon = icon_animation_alloc(&A_Round_loader_8x8);
            model->read_mode = LfRfidReadAsk;
            model->sense_near = false;
            model->sense_card = false;
            model->frame = 0;
            view_tie_icon_animation(read_view->view, model->icon);
        },
        false);

    view_set_draw_callback(read_view->view, lfrfid_view_read_draw_callback);
    view_set_enter_callback(read_view->view, lfrfid_view_read_enter);
    view_set_exit_callback(read_view->view, lfrfid_view_read_exit);
    view_set_input_callback(read_view->view, lfrfid_view_read_input_callback);

    return read_view;
}

void lfrfid_view_read_free(LfRfidReadView* read_view) {
    furi_timer_stop(read_view->anim_timer);
    furi_timer_free(read_view->anim_timer);

    with_view_model(
        read_view->view, LfRfidReadViewModel * model, { icon_animation_free(model->icon); }, false);

    view_free(read_view->view);
    free(read_view);
}

View* lfrfid_view_read_get_view(LfRfidReadView* read_view) {
    return read_view->view;
}

void lfrfid_view_read_set_read_mode(LfRfidReadView* read_view, LfRfidReadViewMode mode) {
    with_view_model(
        read_view->view,
        LfRfidReadViewModel * model,
        {
            icon_animation_stop(model->icon);
            icon_animation_start(model->icon);
            model->read_mode = mode;
        },
        true);
}

void lfrfid_view_read_set_sense(LfRfidReadView* read_view, LfRfidReadSense sense, bool active) {
    furi_check(read_view);
    with_view_model(
        read_view->view,
        LfRfidReadViewModel * model,
        {
            if(sense == LfRfidReadSenseIdle) {
                model->sense_near = false;
                model->sense_card = false;
            } else if(sense == LfRfidReadSenseNear) {
                model->sense_near = active;
            } else {
                model->sense_card = active;
            }
        },
        true);
}

LfRfidReadSense lfrfid_view_read_get_sense(LfRfidReadView* read_view) {
    furi_check(read_view);
    LfRfidReadSense sense = LfRfidReadSenseIdle;
    with_view_model(
        read_view->view,
        LfRfidReadViewModel * model,
        { sense = lfrfid_view_read_model_sense(model); },
        false);
    return sense;
}

void lfrfid_view_read_set_ok_callback(
    LfRfidReadView* read_view,
    LfRfidReadViewOkCallback callback,
    void* context) {
    furi_check(read_view);
    read_view->ok_callback = callback;
    read_view->ok_context = context;
}
