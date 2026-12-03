#include "infrared_debug_view.h"

#include <gui/canvas.h>
#include <gui/elements.h>

#include <stdlib.h>
#include <string.h>

#define INFRARED_DEBUG_TEXT_LENGTH 64

struct InfraredDebugView {
    View* view;
};

typedef struct {
    char text[INFRARED_DEBUG_TEXT_LENGTH];
} InfraredDebugViewModel;

static void infrared_debug_view_draw_callback(Canvas* canvas, void* model) {
    InfraredDebugViewModel* debug_view_model = model;

    // KineticOS portrait (64 x 128): title + rule, decoded signal centered
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "IR monitor");
    canvas_draw_line(canvas, 4, 15, 59, 15);
    // Secondary font keeps "A:0x12345678" inside the 64 px width
    canvas_set_font(canvas, FontSecondary);

    if(strlen(debug_view_model->text)) {
        elements_multiline_text_aligned(
            canvas, 32, 70, AlignCenter, AlignCenter, debug_view_model->text);
    }
}

InfraredDebugView* infrared_debug_view_alloc(void) {
    InfraredDebugView* debug_view = malloc(sizeof(InfraredDebugView));
    debug_view->view = view_alloc();
    view_set_orientation(debug_view->view, ViewOrientationVertical);
    view_allocate_model(debug_view->view, ViewModelTypeLocking, sizeof(InfraredDebugViewModel));
    view_set_draw_callback(debug_view->view, infrared_debug_view_draw_callback);
    view_set_context(debug_view->view, debug_view);
    return debug_view;
}
void infrared_debug_view_free(InfraredDebugView* debug_view) {
    view_free(debug_view->view);
    free(debug_view);
}

View* infrared_debug_view_get_view(InfraredDebugView* debug_view) {
    return debug_view->view;
}

void infrared_debug_view_set_text(InfraredDebugView* debug_view, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);

    InfraredDebugViewModel* model = view_get_model(debug_view->view);
    vsnprintf(model->text, INFRARED_DEBUG_TEXT_LENGTH, fmt, args);
    view_commit_model(debug_view->view, true);

    va_end(args);
}
