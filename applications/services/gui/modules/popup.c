#include "popup.h"
#include <gui/elements.h>
#include <furi.h>
#include "kinetic_portrait.h"

struct Popup {
    View* view;
    void* context;
    PopupCallback callback;

    FuriTimer* timer;
    uint32_t timer_period_in_ms;
    bool timer_enabled;
};

typedef struct {
    const char* text;
    uint8_t x;
    uint8_t y;
    Align horizontal;
    Align vertical;
} TextElement;

typedef struct {
    uint8_t x;
    uint8_t y;
    const Icon* icon;
} IconElement;

typedef struct {
    TextElement header;
    TextElement text;
    IconElement icon;
} PopupModel;

// Portrait layout keeps small glyphs only; large landscape artwork is dropped
#define POPUP_PORTRAIT_ICON_MAX_W (48)
#define POPUP_PORTRAIT_ICON_MAX_H (48)

/** Whether the caller laid the popup out for the 64 px portrait width */
static bool popup_fits_portrait(Canvas* canvas, PopupModel* model) {
    if(model->icon.icon) {
        if(model->icon.x + icon_get_width(model->icon.icon) > KINETIC_PORTRAIT_WIDTH) {
            return false;
        }
    }
    if(model->header.text) {
        canvas_set_font(canvas, FontPrimary);
        if(!kinetic_portrait_text_fits(
               canvas, model->header.x, model->header.horizontal, model->header.text)) {
            return false;
        }
    }
    if(model->text.text) {
        canvas_set_font(canvas, FontSecondary);
        if(!kinetic_portrait_text_fits(
               canvas, model->text.x, model->text.horizontal, model->text.text)) {
            return false;
        }
    }
    return true;
}

/** Kinetic UI Kit layout for landscape-authored popups:
 *  title + rule, optional small icon, centered wrapped body. */
static void popup_draw_portrait(Canvas* canvas, PopupModel* model) {
    int32_t y = 6;
    if(model->header.text) {
        y = kinetic_portrait_text(
            canvas,
            FontPrimary,
            KINETIC_PORTRAIT_MARGIN,
            4,
            KINETIC_PORTRAIT_COLUMN,
            40,
            AlignLeft,
            model->header.text);
        canvas_draw_line(
            canvas,
            KINETIC_PORTRAIT_MARGIN,
            y - 1,
            KINETIC_PORTRAIT_WIDTH - KINETIC_PORTRAIT_MARGIN - 1,
            y - 1);
        y += 4;
    }

    const Icon* icon = model->icon.icon;
    int32_t icon_h = 0;
    if(icon && icon_get_width(icon) <= POPUP_PORTRAIT_ICON_MAX_W &&
       icon_get_height(icon) <= POPUP_PORTRAIT_ICON_MAX_H) {
        icon_h = icon_get_height(icon) + 6;
    } else {
        icon = NULL;
    }

    const int32_t bottom = KINETIC_PORTRAIT_HEIGHT - 2;
    const int32_t text_h =
        model->text.text ?
            kinetic_portrait_text_height(
                canvas, FontSecondary, KINETIC_PORTRAIT_COLUMN, model->text.text) :
            0;

    // Center the icon + body block in the space under the header
    const int32_t block = icon_h + text_h;
    if(block < bottom - y) y += (bottom - y - block) / 2;

    if(icon) {
        canvas_draw_icon(canvas, KINETIC_PORTRAIT_CENTER - icon_get_width(icon) / 2, y, icon);
        y += icon_h;
    }

    if(model->text.text) {
        kinetic_portrait_text(
            canvas,
            FontSecondary,
            KINETIC_PORTRAIT_MARGIN,
            y,
            KINETIC_PORTRAIT_COLUMN,
            bottom,
            AlignCenter,
            model->text.text);
    }
}

static void popup_view_draw_callback(Canvas* canvas, void* _model) {
    PopupModel* model = _model;

    // Prepare canvas
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(kinetic_portrait_is_vertical(canvas) && !popup_fits_portrait(canvas, model)) {
        popup_draw_portrait(canvas, model);
        return;
    }

    if(model->icon.icon != NULL) {
        canvas_draw_icon(canvas, model->icon.x, model->icon.y, model->icon.icon);
    }

    // Draw header
    if(model->header.text != NULL) {
        canvas_set_font(canvas, FontPrimary);
        elements_multiline_text_aligned(
            canvas,
            model->header.x,
            model->header.y,
            model->header.horizontal,
            model->header.vertical,
            model->header.text);
    }

    // Draw text
    if(model->text.text != NULL) {
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas,
            model->text.x,
            model->text.y,
            model->text.horizontal,
            model->text.vertical,
            model->text.text);
    }
}

static void popup_timer_callback(void* context) {
    furi_assert(context);
    Popup* popup = context;

    if(popup->callback) {
        popup->callback(popup->context);
    }
}

static bool popup_view_input_callback(InputEvent* event, void* context) {
    Popup* popup = context;
    bool consumed = false;

    // Process key presses only
    if(event->type == InputTypeShort && popup->callback) {
        popup->callback(popup->context);
        consumed = true;
    }

    return consumed;
}

void popup_start_timer(void* context) {
    Popup* popup = context;
    if(popup->timer_enabled) {
        uint32_t timer_period = furi_ms_to_ticks(popup->timer_period_in_ms);
        if(timer_period == 0) timer_period = 1;

        if(furi_timer_start(popup->timer, timer_period) != FuriStatusOk) {
            furi_crash();
        }
    }
}

void popup_stop_timer(void* context) {
    Popup* popup = context;
    furi_timer_stop(popup->timer);
}

Popup* popup_alloc(void) {
    Popup* popup = malloc(sizeof(Popup));
    popup->view = view_alloc();
    // KineticOS: portrait canvas; landscape-authored layouts are re-laid out
    view_set_orientation(popup->view, ViewOrientationVertical);
    popup->timer = furi_timer_alloc(popup_timer_callback, FuriTimerTypeOnce, popup);
    popup->timer_period_in_ms = 1000;
    popup->timer_enabled = false;

    view_set_context(popup->view, popup);
    view_allocate_model(popup->view, ViewModelTypeLocking, sizeof(PopupModel));
    view_set_draw_callback(popup->view, popup_view_draw_callback);
    view_set_input_callback(popup->view, popup_view_input_callback);
    view_set_enter_callback(popup->view, popup_start_timer);
    view_set_exit_callback(popup->view, popup_stop_timer);

    with_view_model(
        popup->view,
        PopupModel * model,
        {
            model->header.text = NULL;
            model->header.x = 0;
            model->header.y = 0;
            model->header.horizontal = AlignLeft;
            model->header.vertical = AlignBottom;

            model->text.text = NULL;
            model->text.x = 0;
            model->text.y = 0;
            model->text.horizontal = AlignLeft;
            model->text.vertical = AlignBottom;

            model->icon.x = 0;
            model->icon.y = 0;
            model->icon.icon = NULL;
        },
        true);
    return popup;
}

void popup_free(Popup* popup) {
    furi_check(popup);
    furi_timer_free(popup->timer);
    view_free(popup->view);
    free(popup);
}

View* popup_get_view(Popup* popup) {
    furi_check(popup);

    return popup->view;
}

void popup_set_callback(Popup* popup, PopupCallback callback) {
    furi_check(popup);
    popup->callback = callback;
}

void popup_set_context(Popup* popup, void* context) {
    furi_check(popup);
    popup->context = context;
}

void popup_set_header(
    Popup* popup,
    const char* text,
    uint8_t x,
    uint8_t y,
    Align horizontal,
    Align vertical) {
    furi_check(popup);

    with_view_model(
        popup->view,
        PopupModel * model,
        {
            model->header.text = text;
            model->header.x = x;
            model->header.y = y;
            model->header.horizontal = horizontal;
            model->header.vertical = vertical;
        },
        true);
}

void popup_set_text(
    Popup* popup,
    const char* text,
    uint8_t x,
    uint8_t y,
    Align horizontal,
    Align vertical) {
    furi_check(popup);

    with_view_model(
        popup->view,
        PopupModel * model,
        {
            model->text.text = text;
            model->text.x = x;
            model->text.y = y;
            model->text.horizontal = horizontal;
            model->text.vertical = vertical;
        },
        true);
}

void popup_set_icon(Popup* popup, uint8_t x, uint8_t y, const Icon* icon) {
    furi_check(popup);

    with_view_model(
        popup->view,
        PopupModel * model,
        {
            model->icon.x = x;
            model->icon.y = y;
            model->icon.icon = icon;
        },
        true);
}

void popup_set_timeout(Popup* popup, uint32_t timeout_in_ms) {
    furi_check(popup);
    popup->timer_period_in_ms = timeout_in_ms;
}

void popup_enable_timeout(Popup* popup) {
    furi_check(popup);

    popup->timer_enabled = true;
}

void popup_disable_timeout(Popup* popup) {
    furi_check(popup);

    popup->timer_enabled = false;
}

void popup_reset(Popup* popup) {
    furi_check(popup);

    with_view_model(
        popup->view,
        PopupModel * model,
        {
            memset(&model->header, 0, sizeof(model->header));
            memset(&model->text, 0, sizeof(model->text));
            memset(&model->icon, 0, sizeof(model->icon));
        },
        false);
    popup->callback = NULL;
    popup->context = NULL;
    popup->timer_enabled = false;
    popup->timer_period_in_ms = 0;
}
