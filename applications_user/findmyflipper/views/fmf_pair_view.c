#include "fmf_pair_view.h"

#include <furi.h>
#include <gui/elements.h>
#include <findmyflipper_icons.h>

#define FMF_PAIR_PAGES (3)

/* A version 2 QR code is 25 x 25 modules. At 2 px per module that is 50 px,
 * leaving a 7 px quiet zone each side on the 64 px wide screen. */
#define FMF_PAIR_QR_SIZE   (50)
#define FMF_PAIR_QR_X      ((FMF_UI_WIDTH - FMF_PAIR_QR_SIZE) / 2)
#define FMF_PAIR_QR_Y      (20)
#define FMF_PAIR_QR_MODULE (2)

struct FmfPairView {
    View* view;
};

typedef struct {
    uint8_t page;
    bool has_identity;
} FmfPairViewModel;

static void fmf_pair_view_draw_finder(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_frame(canvas, x, y, 7 * FMF_PAIR_QR_MODULE, 7 * FMF_PAIR_QR_MODULE);
    canvas_draw_frame(canvas, x + 1, y + 1, 7 * FMF_PAIR_QR_MODULE - 2, 7 * FMF_PAIR_QR_MODULE - 2);
    canvas_draw_box(
        canvas,
        x + 2 * FMF_PAIR_QR_MODULE,
        y + 2 * FMF_PAIR_QR_MODULE,
        3 * FMF_PAIR_QR_MODULE,
        3 * FMF_PAIR_QR_MODULE);
}

static void fmf_pair_view_draw_qr_placeholder(Canvas* canvas) {
    /* TODO: render a real code. SDK 88.2 has no QR encoder, so one has to be
     * vendored into this app. Until then only the three finder patterns are
     * drawn, which no phone will decode, and the area is labelled. */
    const int32_t far = FMF_PAIR_QR_SIZE - 7 * FMF_PAIR_QR_MODULE;

    fmf_pair_view_draw_finder(canvas, FMF_PAIR_QR_X, FMF_PAIR_QR_Y);
    fmf_pair_view_draw_finder(canvas, FMF_PAIR_QR_X + far, FMF_PAIR_QR_Y);
    fmf_pair_view_draw_finder(canvas, FMF_PAIR_QR_X, FMF_PAIR_QR_Y + far);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        FMF_PAIR_QR_X + FMF_PAIR_QR_SIZE - 2,
        FMF_PAIR_QR_Y + FMF_PAIR_QR_SIZE - 2,
        AlignRight,
        AlignBottom,
        "no QR");
}

static void fmf_pair_view_draw(Canvas* canvas, void* model_ptr) {
    FmfPairViewModel* model = model_ptr;

    canvas_clear(canvas);
    fmf_ui_title(canvas, "Pair");
    canvas_set_font(canvas, FontSecondary);

    switch(model->page) {
    case 0:
        fmf_pair_view_draw_qr_placeholder(canvas);
        elements_multiline_text_aligned(
            canvas,
            FMF_UI_WIDTH / 2,
            76,
            AlignCenter,
            AlignTop,
            model->has_identity ? "Paired.\nCode comes\nlater" : "Pairing is\nnot built\nyet");
        break;
    case 1:
        fmf_ui_chip(canvas, FMF_UI_CONTENT_TOP, "STEP 1", false);
        elements_multiline_text_aligned(
            canvas,
            FMF_UI_WIDTH / 2,
            38,
            AlignCenter,
            AlignTop,
            "Open\nKinetic Pair\non your\nphone and\nscan the\ncode");
        break;
    default:
        fmf_ui_chip(canvas, FMF_UI_CONTENT_TOP, "STEP 2", false);
        elements_multiline_text_aligned(
            canvas,
            FMF_UI_WIDTH / 2,
            38,
            AlignCenter,
            AlignTop,
            "Check the\n6 digits\nmatch, then\nconfirm on\nFlipper");
        break;
    }

    /* Page dots. */
    for(uint8_t i = 0; i < FMF_PAIR_PAGES; i++) {
        int32_t x = FMF_UI_WIDTH / 2 - (FMF_PAIR_PAGES - 1) * 3 + i * 6;
        if(i == model->page) {
            canvas_draw_disc(canvas, x, 110, 1);
        } else {
            canvas_draw_dot(canvas, x, 110);
        }
    }

    fmf_ui_footer(canvas, &I_FmfNext_12x12, &I_FmfBack_12x12);
}

static bool fmf_pair_view_input(InputEvent* event, void* context) {
    FmfPairView* instance = context;
    if(event->type != InputTypeShort) return false;

    if(event->key == InputKeyOk || event->key == InputKeyDown || event->key == InputKeyUp) {
        bool back = event->key == InputKeyUp;
        with_view_model(
            instance->view,
            FmfPairViewModel * model,
            {
                model->page =
                    (uint8_t)((model->page + (back ? FMF_PAIR_PAGES - 1 : 1)) % FMF_PAIR_PAGES);
            },
            true);
        return true;
    }

    return false;
}

FmfPairView* fmf_pair_view_alloc(void) {
    FmfPairView* instance = malloc(sizeof(FmfPairView));

    instance->view = view_alloc();
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(FmfPairViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, fmf_pair_view_draw);
    view_set_input_callback(instance->view, fmf_pair_view_input);

    return instance;
}

void fmf_pair_view_free(FmfPairView* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* fmf_pair_view_get_view(FmfPairView* instance) {
    furi_check(instance);
    return instance->view;
}

void fmf_pair_view_reset(FmfPairView* instance, bool has_identity) {
    furi_check(instance);
    with_view_model(
        instance->view,
        FmfPairViewModel * model,
        {
            model->page = 0;
            model->has_identity = has_identity;
        },
        true);
}
