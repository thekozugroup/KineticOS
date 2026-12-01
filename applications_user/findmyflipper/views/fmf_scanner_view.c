#include "fmf_scanner_view.h"
#include "../findmyflipper.h"

#include <gui/elements.h>
#include <findmyflipper_icons.h>

#define FMF_SCANNER_ROW_TOP      (35)
#define FMF_SCANNER_ROW_HEIGHT   (19)
#define FMF_SCANNER_VISIBLE_ROWS (4)

struct FmfScannerView {
    View* view;
    FmfViewCallback callback;
    void* context;
};

typedef struct {
    FmfScanResult results[FMF_HAL_SCAN_MAX_RESULTS];
    size_t count;
    size_t offset;
    FmfHalStatus scan_status;
    bool is_demo;
} FmfScannerViewModel;

static const char* fmf_scanner_kind_label(FmfTagKind kind) {
    switch(kind) {
    case FmfTagKindKinetic:
        return "Kin";
    case FmfTagKindApple:
        return "Apl";
    case FmfTagKindGoogle:
        return "Ggl";
    default:
        return "?";
    }
}

static void fmf_scanner_view_draw(Canvas* canvas, void* model_ptr) {
    FmfScannerViewModel* model = model_ptr;
    char line[16];

    canvas_clear(canvas);
    fmf_ui_title(canvas, "Scanner");

    if(model->is_demo) {
        fmf_ui_chip(canvas, FMF_UI_CONTENT_TOP, "DEMO", false);
    } else if(model->scan_status != FmfHalStatusOk) {
        fmf_ui_chip(canvas, FMF_UI_CONTENT_TOP, "NO SCAN", false);
    } else {
        snprintf(line, sizeof(line), "%u FOUND", (unsigned)model->count);
        fmf_ui_chip(canvas, FMF_UI_CONTENT_TOP, line, model->count > 0);
    }

    canvas_set_font(canvas, FontSecondary);
    if(model->count == 0) {
        elements_multiline_text_aligned(
            canvas,
            FMF_UI_WIDTH / 2,
            52,
            AlignCenter,
            AlignTop,
            model->scan_status == FmfHalStatusOk ? "No known\ntags nearby" :
                                                   "Scanning is\nnot built\nyet");
    }

    for(size_t row = 0; row < FMF_SCANNER_VISIBLE_ROWS; row++) {
        size_t index = model->offset + row;
        if(index >= model->count) break;

        const FmfScanResult* result = &model->results[index];
        int32_t y = FMF_SCANNER_ROW_TOP + (int32_t)row * FMF_SCANNER_ROW_HEIGHT;

        canvas_draw_str(canvas, 2, y + 8, result->name);
        snprintf(
            line,
            sizeof(line),
            "%s %d",
            fmf_scanner_kind_label(result->kind),
            (int)result->rssi_dbm);
        canvas_draw_str(canvas, 2, y + 16, line);
        fmf_ui_rssi_bars(canvas, 47, y + 6, result->rssi_dbm);

        if(row + 1 < FMF_SCANNER_VISIBLE_ROWS && index + 1 < model->count) {
            for(int32_t x = 2; x < FMF_UI_WIDTH - 2; x += 2) {
                canvas_draw_dot(canvas, x, y + FMF_SCANNER_ROW_HEIGHT - 1);
            }
        }
    }

    /* Scroll hints sit in the unused left footer slot. */
    if(model->offset > 0) canvas_draw_str(canvas, 3, FMF_UI_FOOTER_Y + 5, "^");
    if(model->offset + FMF_SCANNER_VISIBLE_ROWS < model->count) {
        canvas_draw_str(canvas, 3, FMF_UI_FOOTER_Y + 12, "v");
    }

    fmf_ui_footer(canvas, &I_FmfRetry_12x12, &I_FmfBack_12x12);
}

static bool fmf_scanner_view_input(InputEvent* event, void* context) {
    FmfScannerView* instance = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        bool up = event->key == InputKeyUp;
        with_view_model(
            instance->view,
            FmfScannerViewModel * model,
            {
                if(up) {
                    if(model->offset > 0) model->offset--;
                } else if(model->offset + FMF_SCANNER_VISIBLE_ROWS < model->count) {
                    model->offset++;
                }
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        if(instance->callback) {
            instance->callback(instance->context, FindMyFlipperEventScanRefresh);
        }
        return true;
    }

    return false;
}

FmfScannerView* fmf_scanner_view_alloc(void) {
    FmfScannerView* instance = malloc(sizeof(FmfScannerView));

    instance->view = view_alloc();
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(FmfScannerViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, fmf_scanner_view_draw);
    view_set_input_callback(instance->view, fmf_scanner_view_input);

    return instance;
}

void fmf_scanner_view_free(FmfScannerView* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* fmf_scanner_view_get_view(FmfScannerView* instance) {
    furi_check(instance);
    return instance->view;
}

void fmf_scanner_view_set_results(
    FmfScannerView* instance,
    const FmfScanResult* results,
    size_t count,
    FmfHalStatus scan_status,
    bool is_demo) {
    furi_check(instance);
    if(count > FMF_HAL_SCAN_MAX_RESULTS) count = FMF_HAL_SCAN_MAX_RESULTS;
    with_view_model(
        instance->view,
        FmfScannerViewModel * model,
        {
            if(count) memcpy(model->results, results, count * sizeof(FmfScanResult));
            for(size_t i = 0; i < count; i++) {
                model->results[i].name[FMF_HAL_SCAN_NAME_LEN] = '\0';
            }
            model->count = count;
            model->scan_status = scan_status;
            model->is_demo = is_demo;
            if(model->offset + FMF_SCANNER_VISIBLE_ROWS > count) {
                model->offset = count > FMF_SCANNER_VISIBLE_ROWS ?
                                    count - FMF_SCANNER_VISIBLE_ROWS :
                                    0;
            }
        },
        true);
}

void fmf_scanner_view_set_callback(
    FmfScannerView* instance,
    FmfViewCallback callback,
    void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}
