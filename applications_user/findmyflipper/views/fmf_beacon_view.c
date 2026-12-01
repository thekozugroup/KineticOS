#include "fmf_beacon_view.h"
#include "../findmyflipper.h"

#include <gui/elements.h>
#include <findmyflipper_icons.h>

#define FMF_BEACON_ROW_TOP    (36)
#define FMF_BEACON_ROW_HEIGHT (15)

struct FmfBeaconView {
    View* view;
    FmfViewCallback callback;
    void* context;
};

typedef struct {
    FmfBeaconMode cursor;
    FmfBeaconMode active;
    bool has_identity;
    FmfHalStatus last_status;
} FmfBeaconViewModel;

static const char* const fmf_beacon_labels[FmfBeaconModeCount] = {"Off", "On", "Saver"};

static const char* const fmf_beacon_details[FmfBeaconModeCount] = {
    "No adverts",
    "Advert every\n2 s",
    "10 s burst\nper 10 min",
};

static const char* fmf_beacon_chip_text(const FmfBeaconViewModel* model) {
    /* The chip reports what the radio is doing, not what was asked for. */
    if(model->last_status == FmfHalStatusNoIdentity) return "NO KEY";
    if(model->last_status != FmfHalStatusOk) return "NO RADIO";
    switch(model->active) {
    case FmfBeaconModeOn:
        return "ON";
    case FmfBeaconModeSaver:
        return "SAVER";
    default:
        return "OFF";
    }
}

static void fmf_beacon_view_draw(Canvas* canvas, void* model_ptr) {
    FmfBeaconViewModel* model = model_ptr;

    canvas_clear(canvas);
    fmf_ui_title(canvas, "Beacon");
    fmf_ui_chip(
        canvas,
        FMF_UI_CONTENT_TOP,
        fmf_beacon_chip_text(model),
        model->last_status == FmfHalStatusOk && model->active != FmfBeaconModeOff);

    canvas_set_font(canvas, FontPrimary);
    for(size_t i = 0; i < FmfBeaconModeCount; i++) {
        int32_t y = FMF_BEACON_ROW_TOP + (int32_t)i * (FMF_BEACON_ROW_HEIGHT + 1);
        bool focused = i == (size_t)model->cursor;

        canvas_set_color(canvas, ColorBlack);
        if(focused) {
            canvas_draw_rbox(canvas, 0, y, FMF_UI_WIDTH, FMF_BEACON_ROW_HEIGHT, 3);
            canvas_set_color(canvas, ColorWhite);
        }

        /* Radio mark: filled for the mode the radio is really in. */
        canvas_draw_circle(canvas, 9, y + 7, 3);
        if(i == (size_t)model->active) canvas_draw_disc(canvas, 9, y + 7, 1);

        canvas_draw_str_aligned(
            canvas, 18, y + FMF_BEACON_ROW_HEIGHT / 2, AlignLeft, AlignCenter, fmf_beacon_labels[i]);
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    const char* detail = fmf_beacon_details[model->cursor];
    if(model->last_status == FmfHalStatusNoIdentity) {
        detail = "Pair first";
    } else if(model->last_status != FmfHalStatusOk) {
        detail = "Radio not\nbuilt yet";
    }
    elements_multiline_text_aligned(canvas, FMF_UI_WIDTH / 2, 88, AlignCenter, AlignTop, detail);

    fmf_ui_footer(canvas, &I_FmfConfirm_12x12, &I_FmfBack_12x12);
}

static bool fmf_beacon_view_input(InputEvent* event, void* context) {
    FmfBeaconView* instance = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        bool up = event->key == InputKeyUp;
        with_view_model(
            instance->view,
            FmfBeaconViewModel * model,
            {
                model->cursor = (FmfBeaconMode)(
                    (model->cursor + (up ? FmfBeaconModeCount - 1 : 1)) % FmfBeaconModeCount);
                /* A stale failure message should not follow the cursor. */
                model->last_status = FmfHalStatusOk;
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        if(instance->callback) {
            instance->callback(instance->context, FindMyFlipperEventBeaconApply);
        }
        return true;
    }

    return false;
}

FmfBeaconView* fmf_beacon_view_alloc(void) {
    FmfBeaconView* instance = malloc(sizeof(FmfBeaconView));

    instance->view = view_alloc();
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(FmfBeaconViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, fmf_beacon_view_draw);
    view_set_input_callback(instance->view, fmf_beacon_view_input);

    return instance;
}

void fmf_beacon_view_free(FmfBeaconView* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* fmf_beacon_view_get_view(FmfBeaconView* instance) {
    furi_check(instance);
    return instance->view;
}

void fmf_beacon_view_set_state(
    FmfBeaconView* instance,
    FmfBeaconMode cursor,
    FmfBeaconMode active,
    bool has_identity,
    FmfHalStatus last_status) {
    furi_check(instance);
    furi_check(cursor < FmfBeaconModeCount && active < FmfBeaconModeCount);
    with_view_model(
        instance->view,
        FmfBeaconViewModel * model,
        {
            model->cursor = cursor;
            model->active = active;
            model->has_identity = has_identity;
            model->last_status = last_status;
        },
        true);
}

FmfBeaconMode fmf_beacon_view_get_cursor(FmfBeaconView* instance) {
    furi_check(instance);
    FmfBeaconMode cursor = FmfBeaconModeOff;
    with_view_model(
        instance->view, FmfBeaconViewModel * model, { cursor = model->cursor; }, false);
    return cursor;
}

void fmf_beacon_view_set_callback(
    FmfBeaconView* instance,
    FmfViewCallback callback,
    void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}
