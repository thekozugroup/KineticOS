#include "kinetic_status.h"

#include <furi.h>
#include <stddef.h>
#include <gui/elements.h>
#include <assets_icons.h>

#define KINETIC_STATUS_ICON_X      (20)
#define KINETIC_STATUS_ICON_Y      (40)
#define KINETIC_STATUS_ICON_SIZE   (24)
#define KINETIC_STATUS_ICON_CX     (KINETIC_STATUS_ICON_X + KINETIC_STATUS_ICON_SIZE / 2)
#define KINETIC_STATUS_ICON_CY     (KINETIC_STATUS_ICON_Y + KINETIC_STATUS_ICON_SIZE / 2)
#define KINETIC_STATUS_TEXT_Y      (72)
#define KINETIC_STATUS_LINE_PITCH  (10)
#define KINETIC_STATUS_HINT_Y      (111)
#define KINETIC_STATUS_COLUMN      (56)
#define KINETIC_STATUS_FRAME_MS    (250)
#define KINETIC_STATUS_FRAME_COUNT (4)

// 24 x 24 one-bit card icons (XBM, LSB first), 1 px strokes on a 2 px margin.
static const uint8_t kinetic_card_icon_card[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xF8, 0xFF, 0x1F, 0x04, 0x00, 0x20, 0x04, 0x00, 0x20, 0xE4, 0x03, 0x20,
    0xA4, 0x02, 0x20, 0xE4, 0x03, 0x20, 0x04, 0x00, 0x20, 0x04, 0x00, 0x20, 0x04, 0x00, 0x20,
    0xE4, 0xE7, 0x21, 0x04, 0x00, 0x20, 0xF8, 0xFF, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_key[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x01, 0x00, 0x04, 0x02, 0x00,
    0x02, 0x04, 0x00, 0x32, 0xFC, 0x3F, 0x32, 0x00, 0x20, 0x02, 0x7C, 0x17, 0x04, 0x42, 0x05,
    0xF8, 0xC1, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_home[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x00, 0x00, 0x24, 0x00,
    0x00, 0x42, 0x00, 0x00, 0x81, 0x00, 0x80, 0x00, 0x01, 0x40, 0x00, 0x02, 0x20, 0x00, 0x04,
    0x10, 0x00, 0x08, 0x08, 0x00, 0x10, 0x1C, 0x00, 0x38, 0x10, 0x00, 0x08, 0x10, 0x3C, 0x08,
    0x10, 0x24, 0x08, 0x10, 0x24, 0x08, 0x10, 0x24, 0x08, 0x10, 0x24, 0x08, 0xF0, 0xFF, 0x0F,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_office[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0xFF, 0x03,
    0x40, 0x00, 0x02, 0x40, 0xDB, 0x02, 0x40, 0xDB, 0x02, 0x40, 0x00, 0x02, 0x40, 0xDB, 0x02,
    0x40, 0xDB, 0x02, 0x40, 0x00, 0x02, 0x40, 0xDB, 0x02, 0x40, 0xDB, 0x02, 0x40, 0x00, 0x02,
    0x40, 0x3C, 0x02, 0x40, 0x24, 0x02, 0x40, 0x24, 0x02, 0xF0, 0xFF, 0x0F, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_transit[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xFF, 0x01, 0x40, 0x00, 0x02,
    0x20, 0x00, 0x04, 0xA0, 0xFF, 0x05, 0xA0, 0x00, 0x05, 0xA0, 0x00, 0x05, 0xA0, 0x00, 0x05,
    0xA0, 0xFF, 0x05, 0x20, 0x00, 0x04, 0xA0, 0x81, 0x05, 0xA0, 0x81, 0x05, 0x20, 0x00, 0x04,
    0x40, 0x00, 0x02, 0x80, 0xFF, 0x01, 0x00, 0x81, 0x00, 0x80, 0x00, 0x01, 0x40, 0x00, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_lock[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7E, 0x00,
    0x00, 0x81, 0x00, 0x80, 0x00, 0x01, 0x80, 0x00, 0x01, 0x80, 0x00, 0x01, 0x80, 0x00, 0x01,
    0xE0, 0xFF, 0x07, 0x20, 0x00, 0x04, 0x20, 0x00, 0x04, 0x20, 0x18, 0x04, 0x20, 0x18, 0x04,
    0x20, 0x18, 0x04, 0x20, 0x00, 0x04, 0x20, 0x00, 0x04, 0xE0, 0xFF, 0x07, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_star[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00,
    0x00, 0x1C, 0x00, 0x00, 0x1C, 0x00, 0x00, 0x3E, 0x00, 0x00, 0x3E, 0x00, 0xFC, 0xFF, 0x1F,
    0xF8, 0xFF, 0x0F, 0xF0, 0xFF, 0x07, 0xE0, 0xFF, 0x03, 0xC0, 0xFF, 0x01, 0xC0, 0xFF, 0x01,
    0xE0, 0xE3, 0x03, 0xE0, 0xC1, 0x03, 0x70, 0x00, 0x07, 0x30, 0x00, 0x06, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t kinetic_card_icon_bolt[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x03,
    0x00, 0xF8, 0x01, 0x00, 0xFC, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x3F, 0x00, 0x80, 0xFF, 0x00,
    0xC0, 0xFF, 0x00, 0x00, 0xFC, 0x00, 0x00, 0x7C, 0x00, 0x00, 0x3E, 0x00, 0x00, 0x1E, 0x00,
    0x00, 0x0F, 0x00, 0x00, 0x07, 0x00, 0x80, 0x03, 0x00, 0x80, 0x01, 0x00, 0x80, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t* const kinetic_card_icons[KineticCardIconCount] = {
    [KineticCardIconCard] = kinetic_card_icon_card,
    [KineticCardIconKey] = kinetic_card_icon_key,
    [KineticCardIconHome] = kinetic_card_icon_home,
    [KineticCardIconOffice] = kinetic_card_icon_office,
    [KineticCardIconTransit] = kinetic_card_icon_transit,
    [KineticCardIconLock] = kinetic_card_icon_lock,
    [KineticCardIconStar] = kinetic_card_icon_star,
    [KineticCardIconBolt] = kinetic_card_icon_bolt,
};

static const char* const kinetic_card_icon_names[KineticCardIconCount] = {
    [KineticCardIconCard] = "Card",
    [KineticCardIconKey] = "Key",
    [KineticCardIconHome] = "Home",
    [KineticCardIconOffice] = "Office",
    [KineticCardIconTransit] = "Transit",
    [KineticCardIconLock] = "Lock",
    [KineticCardIconStar] = "Star",
    [KineticCardIconBolt] = "Bolt",
};

struct KineticStatus {
    View* view;
    FuriTimer* frame_timer;
    FuriTimer* timeout_timer;
    bool active;
    KineticStatusAnimation animation;
    uint32_t timeout_ms;
    KineticStatusTimeoutCallback timeout_callback;
    void* timeout_context;
    KineticStatusInputCallback input_callback;
    void* input_context;
};

typedef struct {
    FuriString* title;
    FuriString* chip;
    FuriString* text;
    FuriString* detail;
    FuriString* hint;
    FuriString* scratch; // Draw-time buffer, allocated once so drawing never mallocs
    bool chip_filled;
    const Icon* icon;
    KineticCardIcon card_icon;
    bool picker;
    const Icon* footer_center;
    const Icon* footer_right;
    KineticStatusAnimation animation;
    uint8_t frame;
} KineticStatusModel;

const char* kinetic_card_icon_get_name(KineticCardIcon icon) {
    return icon < KineticCardIconCount ? kinetic_card_icon_names[icon] :
                                         kinetic_card_icon_names[0];
}

static void kinetic_status_draw_animation(Canvas* canvas, const KineticStatusModel* model) {
    const int32_t cx = KINETIC_STATUS_ICON_CX;
    const int32_t cy = KINETIC_STATUS_ICON_CY;
    const uint8_t frame = model->frame % KINETIC_STATUS_FRAME_COUNT;

    if(model->animation == KineticStatusAnimationPulse) {
        // Frame 0 rests; frames 1..3 grow a rounded frame from 28 to 32 px.
        if(frame > 0) {
            const int32_t size = 26 + 2 * frame;
            canvas_draw_rframe(canvas, cx - size / 2, cy - size / 2, size, size, 4);
        }
    } else if(model->animation == KineticStatusAnimationSignal) {
        // Up to three arcs on each side, lit one by one.
        for(uint8_t i = 0; i < frame && i < 3; i++) {
            const int32_t offset = 15 + 3 * i;
            const int32_t half = 3 + 2 * i;
            // Right ")"
            canvas_draw_line(
                canvas, cx + offset + 1, cy - half + 1, cx + offset + 1, cy + half - 1);
            canvas_draw_dot(canvas, cx + offset, cy - half);
            canvas_draw_dot(canvas, cx + offset, cy + half);
            // Left "("
            canvas_draw_line(
                canvas, cx - offset - 2, cy - half + 1, cx - offset - 2, cy + half - 1);
            canvas_draw_dot(canvas, cx - offset - 1, cy - half);
            canvas_draw_dot(canvas, cx - offset - 1, cy + half);
        }
    }
}

static void kinetic_status_draw_chip(Canvas* canvas, const KineticStatusModel* model) {
    canvas_set_font(canvas, FontSecondary);
    const char* label = furi_string_get_cstr(model->chip);
    int32_t width = canvas_string_width(canvas, label) + 16;
    if(width > KINETIC_STATUS_COLUMN) width = KINETIC_STATUS_COLUMN;
    const int32_t x = 32 - width / 2;

    canvas_set_color(canvas, ColorBlack);
    if(model->chip_filled) {
        canvas_draw_box(canvas, x, 19, width, 15);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, 19, width, 15);
    }
    canvas_draw_str_aligned(canvas, 32, 23, AlignCenter, AlignTop, label);
    canvas_set_color(canvas, ColorBlack);
}

static void kinetic_status_draw_callback(Canvas* canvas, void* _model) {
    KineticStatusModel* model = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header: title at x = 4, rule at y = 15
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, furi_string_get_cstr(model->title));
    canvas_draw_line(canvas, 4, 15, 59, 15);

    if(!furi_string_empty(model->chip)) kinetic_status_draw_chip(canvas, model);

    if(model->icon) {
        canvas_draw_icon(canvas, KINETIC_STATUS_ICON_X, KINETIC_STATUS_ICON_Y, model->icon);
    } else {
        canvas_draw_xbm(
            canvas,
            KINETIC_STATUS_ICON_X,
            KINETIC_STATUS_ICON_Y,
            KINETIC_STATUS_ICON_SIZE,
            KINETIC_STATUS_ICON_SIZE,
            kinetic_card_icons[model->card_icon]);
    }
    kinetic_status_draw_animation(canvas, model);

    FuriString* scratch = model->scratch;
    int32_t y = KINETIC_STATUS_TEXT_Y;

    if(!furi_string_empty(model->text)) {
        canvas_set_font(canvas, FontPrimary);
        furi_string_set(scratch, model->text);
        elements_string_fit_width(canvas, scratch, KINETIC_STATUS_COLUMN);
        canvas_draw_str_aligned(
            canvas, 32, y, AlignCenter, AlignTop, furi_string_get_cstr(scratch));
        y += 12;
    }

    canvas_set_font(canvas, FontSecondary);
    if(!furi_string_empty(model->detail)) {
        // One line at a time so each is fitted to the column.
        const char* start = furi_string_get_cstr(model->detail);
        while(*start && y < KINETIC_STATUS_HINT_Y - 8) {
            const char* end = strchr(start, '\n');
            const size_t len = end ? (size_t)(end - start) : strlen(start);
            furi_string_set_strn(scratch, start, len);
            elements_string_fit_width(canvas, scratch, KINETIC_STATUS_COLUMN);
            canvas_draw_str_aligned(
                canvas, 32, y, AlignCenter, AlignTop, furi_string_get_cstr(scratch));
            y += KINETIC_STATUS_LINE_PITCH;
            if(!end) break;
            start = end + 1;
        }
    }

    if(model->picker && y < KINETIC_STATUS_HINT_Y - 8) {
        furi_string_printf(scratch, "< %s >", kinetic_card_icon_get_name(model->card_icon));
        canvas_draw_str_aligned(
            canvas, 32, y, AlignCenter, AlignTop, furi_string_get_cstr(scratch));
    }

    if(!furi_string_empty(model->hint)) {
        furi_string_set(scratch, model->hint);
        elements_string_fit_width(canvas, scratch, KINETIC_STATUS_COLUMN);
        canvas_draw_str_aligned(
            canvas,
            32,
            KINETIC_STATUS_HINT_Y,
            AlignCenter,
            AlignBottom,
            furi_string_get_cstr(scratch));
    }

    // Footer: center = OK, right = Back
    if(model->footer_center) canvas_draw_icon(canvas, 26, 116, model->footer_center);
    if(model->footer_right) canvas_draw_icon(canvas, 49, 116, model->footer_right);
}

static bool kinetic_status_input_callback(InputEvent* event, void* context) {
    KineticStatus* status = context;
    bool consumed = false;

    // Keys arrive already remapped for the portrait orientation.
    if(event->key == InputKeyOk || event->key == InputKeyLeft || event->key == InputKeyRight) {
        if(status->input_callback) {
            if(event->type == InputTypeShort) {
                status->input_callback(status->input_context, event->key);
            }
            consumed = true;
        }
    }

    return consumed;
}

static void kinetic_status_frame_timer_callback(void* context) {
    KineticStatus* status = context;
    with_view_model(status->view, KineticStatusModel * model, { model->frame++; }, true);
}

static void kinetic_status_timeout_timer_callback(void* context) {
    KineticStatus* status = context;
    if(status->timeout_callback) status->timeout_callback(status->timeout_context);
}

static void kinetic_status_update_frame_timer(KineticStatus* status) {
    if(status->active && status->animation != KineticStatusAnimationNone) {
        if(!furi_timer_is_running(status->frame_timer)) {
            furi_timer_start(status->frame_timer, furi_ms_to_ticks(KINETIC_STATUS_FRAME_MS));
        }
    } else {
        furi_timer_stop(status->frame_timer);
    }
}

static void kinetic_status_enter_callback(void* context) {
    KineticStatus* status = context;
    status->active = true;
    kinetic_status_update_frame_timer(status);
    if(status->timeout_ms && status->timeout_callback) {
        furi_timer_start(status->timeout_timer, furi_ms_to_ticks(status->timeout_ms));
    }
}

static void kinetic_status_exit_callback(void* context) {
    KineticStatus* status = context;
    status->active = false;
    furi_timer_stop(status->frame_timer);
    furi_timer_stop(status->timeout_timer);
}

KineticStatus* kinetic_status_alloc(void) {
    KineticStatus* status = malloc(sizeof(KineticStatus));
    status->active = false;
    status->view = view_alloc();
    view_set_orientation(status->view, ViewOrientationVertical);
    view_allocate_model(status->view, ViewModelTypeLocking, sizeof(KineticStatusModel));
    view_set_context(status->view, status);
    view_set_draw_callback(status->view, kinetic_status_draw_callback);
    view_set_input_callback(status->view, kinetic_status_input_callback);
    view_set_enter_callback(status->view, kinetic_status_enter_callback);
    view_set_exit_callback(status->view, kinetic_status_exit_callback);

    status->frame_timer =
        furi_timer_alloc(kinetic_status_frame_timer_callback, FuriTimerTypePeriodic, status);
    status->timeout_timer =
        furi_timer_alloc(kinetic_status_timeout_timer_callback, FuriTimerTypeOnce, status);

    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            model->title = furi_string_alloc();
            model->chip = furi_string_alloc();
            model->text = furi_string_alloc();
            model->detail = furi_string_alloc();
            model->hint = furi_string_alloc();
            model->scratch = furi_string_alloc();
        },
        false);
    kinetic_status_reset(status);

    return status;
}

void kinetic_status_free(KineticStatus* status) {
    furi_check(status);
    furi_timer_stop(status->frame_timer);
    furi_timer_stop(status->timeout_timer);
    furi_timer_free(status->frame_timer);
    furi_timer_free(status->timeout_timer);

    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->chip);
            furi_string_free(model->text);
            furi_string_free(model->detail);
            furi_string_free(model->hint);
            furi_string_free(model->scratch);
        },
        false);
    view_free(status->view);
    free(status);
}

View* kinetic_status_get_view(KineticStatus* status) {
    furi_check(status);
    return status->view;
}

void kinetic_status_reset(KineticStatus* status) {
    furi_check(status);
    status->animation = KineticStatusAnimationNone;
    kinetic_status_update_frame_timer(status);
    furi_timer_stop(status->timeout_timer);
    status->timeout_ms = 0;
    status->timeout_callback = NULL;
    status->timeout_context = NULL;
    status->input_callback = NULL;
    status->input_context = NULL;

    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            furi_string_reset(model->title);
            furi_string_reset(model->chip);
            furi_string_reset(model->text);
            furi_string_reset(model->detail);
            furi_string_reset(model->hint);
            model->chip_filled = false;
            model->icon = NULL;
            model->card_icon = KineticCardIconCard;
            model->picker = false;
            model->footer_center = NULL;
            model->footer_right = NULL;
            model->animation = KineticStatusAnimationNone;
            model->frame = 0;
        },
        true);
}

static void kinetic_status_set_string(KineticStatus* status, size_t offset, const char* value) {
    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            FuriString* target = *(FuriString**)((uint8_t*)model + offset);
            furi_string_set(target, value ? value : "");
        },
        true);
}

void kinetic_status_set_title(KineticStatus* status, const char* title) {
    furi_check(status);
    kinetic_status_set_string(status, offsetof(KineticStatusModel, title), title);
}

void kinetic_status_set_chip(KineticStatus* status, const char* label, bool filled) {
    furi_check(status);
    kinetic_status_set_string(status, offsetof(KineticStatusModel, chip), label);
    with_view_model(
        status->view, KineticStatusModel * model, { model->chip_filled = filled; }, true);
}

void kinetic_status_set_icon(KineticStatus* status, const Icon* icon) {
    furi_check(status);
    with_view_model(status->view, KineticStatusModel * model, { model->icon = icon; }, true);
}

void kinetic_status_set_card_icon(KineticStatus* status, KineticCardIcon icon) {
    furi_check(status);
    if(icon >= KineticCardIconCount) icon = KineticCardIconCard;
    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            model->icon = NULL;
            model->card_icon = icon;
        },
        true);
}

KineticCardIcon kinetic_status_get_card_icon(KineticStatus* status) {
    furi_check(status);
    KineticCardIcon icon = KineticCardIconCard;
    with_view_model(status->view, KineticStatusModel * model, { icon = model->card_icon; }, false);
    return icon;
}

void kinetic_status_set_text(KineticStatus* status, const char* text) {
    furi_check(status);
    kinetic_status_set_string(status, offsetof(KineticStatusModel, text), text);
}

void kinetic_status_set_detail(KineticStatus* status, const char* detail) {
    furi_check(status);
    kinetic_status_set_string(status, offsetof(KineticStatusModel, detail), detail);
}

void kinetic_status_set_picker(KineticStatus* status, bool show) {
    furi_check(status);
    with_view_model(status->view, KineticStatusModel * model, { model->picker = show; }, true);
}

void kinetic_status_set_hint(KineticStatus* status, const char* hint) {
    furi_check(status);
    kinetic_status_set_string(status, offsetof(KineticStatusModel, hint), hint);
}

void kinetic_status_set_footer(KineticStatus* status, const Icon* center, const Icon* right) {
    furi_check(status);
    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            model->footer_center = center;
            model->footer_right = right;
        },
        true);
}

void kinetic_status_set_animation(KineticStatus* status, KineticStatusAnimation animation) {
    furi_check(status);
    status->animation = animation;
    with_view_model(
        status->view,
        KineticStatusModel * model,
        {
            model->animation = animation;
            model->frame = 0;
        },
        true);
    kinetic_status_update_frame_timer(status);
}

void kinetic_status_set_input_callback(
    KineticStatus* status,
    KineticStatusInputCallback callback,
    void* context) {
    furi_check(status);
    status->input_callback = callback;
    status->input_context = context;
}

void kinetic_status_set_timeout(
    KineticStatus* status,
    uint32_t timeout_ms,
    KineticStatusTimeoutCallback callback,
    void* context) {
    furi_check(status);
    status->timeout_ms = timeout_ms;
    status->timeout_callback = callback;
    status->timeout_context = context;
    if(status->active && timeout_ms && callback) {
        furi_timer_start(status->timeout_timer, furi_ms_to_ticks(timeout_ms));
    }
}
