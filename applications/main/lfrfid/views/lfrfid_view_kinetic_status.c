#include "lfrfid_view_kinetic_status.h"
#include <gui/elements.h>
#include <assets_icons.h>
#include <furi.h>

#define KSTATUS_MARGIN        4
#define KSTATUS_COLUMN        56
#define KSTATUS_CENTER        32
#define KSTATUS_HEADER_RULE_Y 15
#define KSTATUS_CHIP_Y        20
#define KSTATUS_CHIP_H        15
#define KSTATUS_CHIP_PAD      8
#define KSTATUS_GLYPH_X       20
#define KSTATUS_GLYPH_Y_PLAIN 30
#define KSTATUS_RIPPLE_ROOM   4
#define KSTATUS_HINT_Y        103
#define KSTATUS_FOOTER_Y      116
#define KSTATUS_FOOTER_LEFT   4
#define KSTATUS_FOOTER_MID    26
#define KSTATUS_FOOTER_RIGHT  49
#define KSTATUS_ARROW_W       4

// Compact layout (Card Found): chip, two detail lines and up to four action rows
#define KSTATUS_COMPACT_CHIP_Y 19
#define KSTATUS_COMPACT_CHIP_H 14
#define KSTATUS_COMPACT_BODY_Y 36
#define KSTATUS_COMPACT_LINE   9
#define KSTATUS_ROW_X          3
#define KSTATUS_ROW_W          58
#define KSTATUS_ROW_H          13
#define KSTATUS_ROW_PITCH      14
#define KSTATUS_ROW_RADIUS     4
#define KSTATUS_ROW_LABEL_X    7
#define KSTATUS_ROW_BOTTOM     111
#define KSTATUS_ANIM_PERIOD_MS 160
#define KSTATUS_RIPPLE_PHASES  4

struct LfRfidKineticStatus {
    View* view;
    FuriTimer* anim_timer;
    FuriTimer* timeout_timer;
    LfRfidKineticStatusCallback callback;
    void* context;
    uint32_t timeout_ms;
    bool dismiss_on_key;
    bool entered;
};

typedef struct {
    FuriString* header;
    FuriString* chip;
    FuriString* title;
    FuriString* body;
    FuriString* hint;
    FuriString* footer_left;
    FuriString* scratch; // Draw-time buffer, allocated once so drawing never mallocs
    FuriString* actions[LFRFID_KINETIC_STATUS_MAX_ACTIONS];
    size_t action_count;
    size_t selected;
    const Icon* footer_center;
    const Icon* footer_right;
    LfRfidKineticGlyph glyph;
    LfRfidKineticIcon tag_icon;
    bool chip_filled;
    bool ripples;
    bool title_arrows;
    uint32_t frame;
} LfRfidKineticStatusModel;

static void lfrfid_kinetic_status_draw_fit(
    Canvas* canvas,
    FuriString* tmp,
    FuriString* text,
    int32_t x,
    int32_t y,
    Align horizontal,
    size_t width) {
    furi_string_set(tmp, text);
    elements_string_fit_width(canvas, tmp, width);
    canvas_draw_str_aligned(canvas, x, y, horizontal, AlignTop, furi_string_get_cstr(tmp));
}

static void lfrfid_kinetic_status_draw_ripples(Canvas* canvas, int32_t glyph_y, uint32_t frame) {
    // Three signal arcs on each side grow outwards, then rest for one frame
    const uint32_t phase = frame % KSTATUS_RIPPLE_PHASES;
    const int32_t center_y = glyph_y + LFRFID_KINETIC_ICON_SIZE / 2;

    for(uint32_t k = 0; k < 3 && k < phase; k++) {
        const int32_t half = 3 + 2 * (int32_t)k;
        const int32_t left = KSTATUS_GLYPH_X - 3 - 3 * (int32_t)k;
        const int32_t right = KSTATUS_GLYPH_X + LFRFID_KINETIC_ICON_SIZE + 2 + 3 * (int32_t)k;

        canvas_draw_line(canvas, left, center_y - half + 1, left, center_y + half - 2);
        canvas_draw_dot(canvas, left + 1, center_y - half);
        canvas_draw_dot(canvas, left + 1, center_y + half - 1);

        canvas_draw_line(canvas, right, center_y - half + 1, right, center_y + half - 2);
        canvas_draw_dot(canvas, right - 1, center_y - half);
        canvas_draw_dot(canvas, right - 1, center_y + half - 1);
    }
}

static void lfrfid_kinetic_status_draw_chip(
    Canvas* canvas,
    FuriString* tmp,
    FuriString* label,
    bool filled,
    int32_t y,
    int32_t height) {
    canvas_set_font(canvas, FontSecondary);
    furi_string_set(tmp, label);
    elements_string_fit_width(canvas, tmp, KSTATUS_COLUMN - 2 * KSTATUS_CHIP_PAD);
    int32_t width =
        (int32_t)canvas_string_width(canvas, furi_string_get_cstr(tmp)) + 2 * KSTATUS_CHIP_PAD;
    if(width > KSTATUS_COLUMN) width = KSTATUS_COLUMN;
    const int32_t x = KSTATUS_CENTER - width / 2;

    if(filled) {
        canvas_draw_box(canvas, x, y, width, height);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, y, width, height);
    }
    canvas_draw_str_aligned(
        canvas,
        KSTATUS_CENTER,
        y + (height - 7) / 2,
        AlignCenter,
        AlignTop,
        furi_string_get_cstr(tmp));
    canvas_set_color(canvas, ColorBlack);
}

static int32_t lfrfid_kinetic_status_draw_lines(
    Canvas* canvas,
    FuriString* tmp,
    FuriString* text,
    int32_t y,
    int32_t pitch) {
    canvas_set_font(canvas, FontSecondary);
    const char* cursor = furi_string_get_cstr(text);

    while(*cursor) {
        const char* end = strchr(cursor, '\n');
        const size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
        furi_string_set_strn(tmp, cursor, length);
        elements_string_fit_width(canvas, tmp, KSTATUS_COLUMN);
        canvas_draw_str_aligned(
            canvas, KSTATUS_CENTER, y, AlignCenter, AlignTop, furi_string_get_cstr(tmp));
        y += pitch;
        cursor += length + (end ? 1 : 0);
    }

    return y;
}

static void lfrfid_kinetic_status_draw_callback(Canvas* canvas, void* _model) {
    LfRfidKineticStatusModel* model = _model;
    FuriString* tmp = model->scratch;
    const bool compact = model->action_count > 0;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header + 1px rule
    canvas_set_font(canvas, FontPrimary);
    lfrfid_kinetic_status_draw_fit(
        canvas, tmp, model->header, KSTATUS_MARGIN, 4, AlignLeft, KSTATUS_COLUMN);
    canvas_draw_line(
        canvas,
        KSTATUS_MARGIN,
        KSTATUS_HEADER_RULE_Y,
        KSTATUS_MARGIN + KSTATUS_COLUMN - 1,
        KSTATUS_HEADER_RULE_Y);

    int32_t y = compact ? KSTATUS_COMPACT_CHIP_Y : KSTATUS_CHIP_Y;

    if(!furi_string_empty(model->chip)) {
        const int32_t height = compact ? KSTATUS_COMPACT_CHIP_H : KSTATUS_CHIP_H;
        lfrfid_kinetic_status_draw_chip(canvas, tmp, model->chip, model->chip_filled, y, height);
        y += height + 5;
    } else if(!compact) {
        y = KSTATUS_GLYPH_Y_PLAIN;
    }

    if(compact) {
        // Detail lines, then the action rows anchored above the footer
        lfrfid_kinetic_status_draw_lines(
            canvas, tmp, model->body, KSTATUS_COMPACT_BODY_Y, KSTATUS_COMPACT_LINE);

        const int32_t rows_y =
            KSTATUS_ROW_BOTTOM + 1 - (int32_t)model->action_count * KSTATUS_ROW_PITCH;
        canvas_set_font(canvas, FontPrimary);
        for(size_t i = 0; i < model->action_count; i++) {
            const int32_t row_y = rows_y + (int32_t)i * KSTATUS_ROW_PITCH;
            if(i == model->selected) {
                canvas_draw_rbox(
                    canvas, KSTATUS_ROW_X, row_y, KSTATUS_ROW_W, KSTATUS_ROW_H, KSTATUS_ROW_RADIUS);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(
                canvas, KSTATUS_ROW_LABEL_X, row_y + 10, furi_string_get_cstr(model->actions[i]));
            canvas_set_color(canvas, ColorBlack);
        }
    } else {
        if(model->glyph != LfRfidKineticGlyphNone) {
            if(model->ripples) y += KSTATUS_RIPPLE_ROOM;

            if(model->glyph == LfRfidKineticGlyphTag) {
                lfrfid_kinetic_icon_draw(canvas, KSTATUS_GLYPH_X, y, model->tag_icon);
            } else if(model->glyph == LfRfidKineticGlyphCheck) {
                canvas_draw_icon(canvas, KSTATUS_GLYPH_X, y, &I_KineticTagCheck_24x24);
            } else {
                lfrfid_kinetic_icon_draw_warning(canvas, KSTATUS_GLYPH_X, y);
            }

            if(model->ripples) {
                lfrfid_kinetic_status_draw_ripples(canvas, y, model->frame);
            }

            y += LFRFID_KINETIC_ICON_SIZE + (model->ripples ? KSTATUS_RIPPLE_ROOM : 0) + 6;
        }

        if(!furi_string_empty(model->title)) {
            const size_t budget =
                model->title_arrows ? KSTATUS_COLUMN - 2 * (KSTATUS_ARROW_W + 4) : KSTATUS_COLUMN;
            canvas_set_font(canvas, FontPrimary);
            if(canvas_string_width(canvas, furi_string_get_cstr(model->title)) > budget) {
                canvas_set_font(canvas, FontSecondary);
            }
            lfrfid_kinetic_status_draw_fit(
                canvas, tmp, model->title, KSTATUS_CENTER, y, AlignCenter, budget);
            if(model->title_arrows) {
                canvas_draw_icon(canvas, KSTATUS_MARGIN, y + 1, &I_ButtonLeft_4x7);
                canvas_draw_icon(
                    canvas,
                    KSTATUS_MARGIN + KSTATUS_COLUMN - KSTATUS_ARROW_W,
                    y + 1,
                    &I_ButtonRight_4x7);
            }
            y += 12;
        }

        lfrfid_kinetic_status_draw_lines(canvas, tmp, model->body, y, 10);

        if(!furi_string_empty(model->hint)) {
            canvas_set_font(canvas, FontSecondary);
            lfrfid_kinetic_status_draw_fit(
                canvas,
                tmp,
                model->hint,
                KSTATUS_CENTER,
                KSTATUS_HINT_Y,
                AlignCenter,
                KSTATUS_COLUMN);
        }
    }

    // Footer: left result/position, center OK action, right Back action
    if(!furi_string_empty(model->footer_left)) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            KSTATUS_FOOTER_LEFT,
            KSTATUS_FOOTER_Y + 6,
            AlignLeft,
            AlignCenter,
            furi_string_get_cstr(model->footer_left));
    }
    if(model->footer_center) {
        canvas_draw_icon(canvas, KSTATUS_FOOTER_MID, KSTATUS_FOOTER_Y, model->footer_center);
    }
    if(model->footer_right) {
        canvas_draw_icon(canvas, KSTATUS_FOOTER_RIGHT, KSTATUS_FOOTER_Y, model->footer_right);
    }
}

static void
    lfrfid_kinetic_status_send(LfRfidKineticStatus* status, LfRfidKineticStatusEvent event) {
    LfRfidKineticStatusCallback callback = status->callback;
    if(callback) callback(status->context, event);
}

static bool lfrfid_kinetic_status_input_callback(InputEvent* event, void* context) {
    LfRfidKineticStatus* status = context;

    // Back always goes to the scene manager
    if(event->key == InputKeyBack) return false;

    const bool press = event->type == InputTypeShort;
    const bool repeat = press || event->type == InputTypeRepeat;

    if(status->dismiss_on_key) {
        if(press) lfrfid_kinetic_status_send(status, LfRfidKineticStatusEventDismiss);
        return true;
    }

    size_t action_count = 0;
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        { action_count = model->action_count; },
        false);

    if(event->key == InputKeyOk) {
        if(press) lfrfid_kinetic_status_send(status, LfRfidKineticStatusEventOk);
    } else if(action_count > 0 && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        if(repeat) {
            const bool up = event->key == InputKeyUp;
            with_view_model(
                status->view,
                LfRfidKineticStatusModel * model,
                {
                    if(up) {
                        model->selected = model->selected == 0 ? model->action_count - 1 :
                                                                 model->selected - 1;
                    } else {
                        model->selected =
                            model->selected + 1 >= model->action_count ? 0 : model->selected + 1;
                    }
                },
                true);
        }
    } else if(event->key == InputKeyLeft || event->key == InputKeyUp) {
        if(repeat) lfrfid_kinetic_status_send(status, LfRfidKineticStatusEventPrev);
    } else if(event->key == InputKeyRight || event->key == InputKeyDown) {
        if(repeat) lfrfid_kinetic_status_send(status, LfRfidKineticStatusEventNext);
    }

    return true;
}

static void lfrfid_kinetic_status_anim_callback(void* context) {
    LfRfidKineticStatus* status = context;
    bool redraw = false;
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            model->frame++;
            redraw = model->ripples;
        },
        redraw);
}

static void lfrfid_kinetic_status_timeout_callback(void* context) {
    LfRfidKineticStatus* status = context;
    lfrfid_kinetic_status_send(status, LfRfidKineticStatusEventDismiss);
}

static void lfrfid_kinetic_status_start_timeout(LfRfidKineticStatus* status) {
    furi_timer_stop(status->timeout_timer);
    if(status->timeout_ms > 0) {
        furi_timer_start(status->timeout_timer, furi_ms_to_ticks(status->timeout_ms));
    }
}

static void lfrfid_kinetic_status_enter_callback(void* context) {
    LfRfidKineticStatus* status = context;
    status->entered = true;
    furi_timer_start(status->anim_timer, furi_ms_to_ticks(KSTATUS_ANIM_PERIOD_MS));
    lfrfid_kinetic_status_start_timeout(status);
}

static void lfrfid_kinetic_status_exit_callback(void* context) {
    LfRfidKineticStatus* status = context;
    status->entered = false;
    furi_timer_stop(status->anim_timer);
    furi_timer_stop(status->timeout_timer);
}

LfRfidKineticStatus* lfrfid_kinetic_status_alloc(void) {
    LfRfidKineticStatus* status = malloc(sizeof(LfRfidKineticStatus));
    status->view = view_alloc();
    status->callback = NULL;
    status->context = NULL;
    status->timeout_ms = 0;
    status->dismiss_on_key = false;
    status->entered = false;
    status->anim_timer =
        furi_timer_alloc(lfrfid_kinetic_status_anim_callback, FuriTimerTypePeriodic, status);
    status->timeout_timer =
        furi_timer_alloc(lfrfid_kinetic_status_timeout_callback, FuriTimerTypeOnce, status);

    view_set_context(status->view, status);
    view_allocate_model(status->view, ViewModelTypeLocking, sizeof(LfRfidKineticStatusModel));
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            model->header = furi_string_alloc();
            model->chip = furi_string_alloc();
            model->title = furi_string_alloc();
            model->body = furi_string_alloc();
            model->hint = furi_string_alloc();
            model->footer_left = furi_string_alloc();
            model->scratch = furi_string_alloc();
            for(size_t i = 0; i < LFRFID_KINETIC_STATUS_MAX_ACTIONS; i++) {
                model->actions[i] = furi_string_alloc();
            }
            model->action_count = 0;
            model->selected = 0;
            model->footer_center = NULL;
            model->footer_right = NULL;
            model->glyph = LfRfidKineticGlyphNone;
            model->tag_icon = LfRfidKineticIconCard;
            model->chip_filled = false;
            model->ripples = false;
            model->title_arrows = false;
            model->frame = 0;
        },
        false);

    view_set_draw_callback(status->view, lfrfid_kinetic_status_draw_callback);
    view_set_input_callback(status->view, lfrfid_kinetic_status_input_callback);
    view_set_enter_callback(status->view, lfrfid_kinetic_status_enter_callback);
    view_set_exit_callback(status->view, lfrfid_kinetic_status_exit_callback);
    view_set_orientation(status->view, ViewOrientationVertical);

    return status;
}

void lfrfid_kinetic_status_free(LfRfidKineticStatus* status) {
    furi_check(status);
    furi_timer_stop(status->anim_timer);
    furi_timer_stop(status->timeout_timer);
    furi_timer_free(status->anim_timer);
    furi_timer_free(status->timeout_timer);

    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            furi_string_free(model->header);
            furi_string_free(model->chip);
            furi_string_free(model->title);
            furi_string_free(model->body);
            furi_string_free(model->hint);
            furi_string_free(model->footer_left);
            furi_string_free(model->scratch);
            for(size_t i = 0; i < LFRFID_KINETIC_STATUS_MAX_ACTIONS; i++) {
                furi_string_free(model->actions[i]);
            }
        },
        false);
    view_free(status->view);
    free(status);
}

View* lfrfid_kinetic_status_get_view(LfRfidKineticStatus* status) {
    furi_check(status);
    return status->view;
}

void lfrfid_kinetic_status_reset(LfRfidKineticStatus* status) {
    furi_check(status);
    furi_timer_stop(status->timeout_timer);
    status->callback = NULL;
    status->context = NULL;
    status->timeout_ms = 0;
    status->dismiss_on_key = false;

    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            furi_string_reset(model->header);
            furi_string_reset(model->chip);
            furi_string_reset(model->title);
            furi_string_reset(model->body);
            furi_string_reset(model->hint);
            furi_string_reset(model->footer_left);
            for(size_t i = 0; i < LFRFID_KINETIC_STATUS_MAX_ACTIONS; i++) {
                furi_string_reset(model->actions[i]);
            }
            model->action_count = 0;
            model->selected = 0;
            model->footer_center = NULL;
            model->footer_right = NULL;
            model->glyph = LfRfidKineticGlyphNone;
            model->tag_icon = LfRfidKineticIconCard;
            model->chip_filled = false;
            model->ripples = false;
            model->title_arrows = false;
            model->frame = 0;
        },
        false);
}

void lfrfid_kinetic_status_set_callback(
    LfRfidKineticStatus* status,
    LfRfidKineticStatusCallback callback,
    void* context) {
    furi_check(status);
    status->callback = callback;
    status->context = context;
}

static void lfrfid_kinetic_status_set_string(FuriString* target, const char* text) {
    if(text) {
        furi_string_set(target, text);
    } else {
        furi_string_reset(target);
    }
}

void lfrfid_kinetic_status_set_header(LfRfidKineticStatus* status, const char* header) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        { lfrfid_kinetic_status_set_string(model->header, header); },
        true);
}

void lfrfid_kinetic_status_set_chip(LfRfidKineticStatus* status, const char* label, bool filled) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            lfrfid_kinetic_status_set_string(model->chip, label);
            model->chip_filled = filled;
        },
        true);
}

void lfrfid_kinetic_status_set_glyph(LfRfidKineticStatus* status, LfRfidKineticGlyph glyph) {
    furi_check(status);
    with_view_model(
        status->view, LfRfidKineticStatusModel * model, { model->glyph = glyph; }, true);
}

void lfrfid_kinetic_status_set_tag_icon(LfRfidKineticStatus* status, LfRfidKineticIcon icon) {
    furi_check(status);
    with_view_model(
        status->view, LfRfidKineticStatusModel * model, { model->tag_icon = icon; }, true);
}

void lfrfid_kinetic_status_set_ripples(LfRfidKineticStatus* status, bool ripples) {
    furi_check(status);
    with_view_model(
        status->view, LfRfidKineticStatusModel * model, { model->ripples = ripples; }, true);
}

void lfrfid_kinetic_status_set_title(LfRfidKineticStatus* status, const char* title) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        { lfrfid_kinetic_status_set_string(model->title, title); },
        true);
}

void lfrfid_kinetic_status_set_title_arrows(LfRfidKineticStatus* status, bool arrows) {
    furi_check(status);
    with_view_model(
        status->view, LfRfidKineticStatusModel * model, { model->title_arrows = arrows; }, true);
}

void lfrfid_kinetic_status_set_body(LfRfidKineticStatus* status, const char* body) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        { lfrfid_kinetic_status_set_string(model->body, body); },
        true);
}

void lfrfid_kinetic_status_set_hint(LfRfidKineticStatus* status, const char* hint) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        { lfrfid_kinetic_status_set_string(model->hint, hint); },
        true);
}

void lfrfid_kinetic_status_set_footer(
    LfRfidKineticStatus* status,
    const char* left,
    const Icon* center,
    const Icon* right) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            lfrfid_kinetic_status_set_string(model->footer_left, left);
            model->footer_center = center;
            model->footer_right = right;
        },
        true);
}

void lfrfid_kinetic_status_add_action(LfRfidKineticStatus* status, const char* label) {
    furi_check(status);
    furi_check(label);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            if(model->action_count < LFRFID_KINETIC_STATUS_MAX_ACTIONS) {
                furi_string_set(model->actions[model->action_count++], label);
            }
        },
        true);
}

void lfrfid_kinetic_status_set_selected(LfRfidKineticStatus* status, size_t index) {
    furi_check(status);
    with_view_model(
        status->view,
        LfRfidKineticStatusModel * model,
        {
            if(model->action_count == 0) {
                model->selected = 0;
            } else {
                model->selected = index < model->action_count ? index : 0;
            }
        },
        true);
}

size_t lfrfid_kinetic_status_get_selected(LfRfidKineticStatus* status) {
    furi_check(status);
    size_t selected = 0;
    with_view_model(
        status->view, LfRfidKineticStatusModel * model, { selected = model->selected; }, false);
    return selected;
}

void lfrfid_kinetic_status_set_dismiss_on_key(LfRfidKineticStatus* status, bool dismiss) {
    furi_check(status);
    status->dismiss_on_key = dismiss;
}

void lfrfid_kinetic_status_set_timeout(LfRfidKineticStatus* status, uint32_t timeout_ms) {
    furi_check(status);
    status->timeout_ms = timeout_ms;
    if(status->entered) {
        lfrfid_kinetic_status_start_timeout(status);
    }
}
