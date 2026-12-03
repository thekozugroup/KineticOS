#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>

#include "../desktop_i.h"
#include "desktop_view_lock_menu.h"

typedef enum {
    DesktopLockMenuIndexLock,
    DesktopLockMenuIndexStealth,
    DesktopLockMenuIndexDummy,

    DesktopLockMenuIndexTotalCount
} DesktopLockMenuIndex;

// KineticOS: "Dummy Mode" is not offered. The row only appears (as "Default Mode")
// while a legacy dummy_mode setting is still active, so the user can leave it.
static uint8_t desktop_lock_menu_visible_count(const DesktopLockMenuViewModel* model) {
    return model->dummy_mode ? DesktopLockMenuIndexTotalCount : DesktopLockMenuIndexDummy;
}

void desktop_lock_menu_set_callback(
    DesktopLockMenuView* lock_menu,
    DesktopLockMenuViewCallback callback,
    void* context) {
    furi_assert(lock_menu);
    furi_assert(callback);
    lock_menu->callback = callback;
    lock_menu->context = context;
}

void desktop_lock_menu_set_dummy_mode_state(DesktopLockMenuView* lock_menu, bool dummy_mode) {
    with_view_model(
        lock_menu->view,
        DesktopLockMenuViewModel * model,
        {
            model->dummy_mode = dummy_mode;
            if(model->idx >= desktop_lock_menu_visible_count(model)) model->idx = 0;
        },
        true);
}

void desktop_lock_menu_set_stealth_mode_state(DesktopLockMenuView* lock_menu, bool stealth_mode) {
    with_view_model(
        lock_menu->view,
        DesktopLockMenuViewModel * model,
        { model->stealth_mode = stealth_mode; },
        true);
}

void desktop_lock_menu_set_idx(DesktopLockMenuView* lock_menu, uint8_t idx) {
    furi_assert(idx < DesktopLockMenuIndexTotalCount);
    with_view_model(
        lock_menu->view, DesktopLockMenuViewModel * model, { model->idx = idx; }, true);
}

void desktop_lock_menu_draw_callback(Canvas* canvas, void* model) {
    DesktopLockMenuViewModel* m = model;

    // KineticOS portrait kit: title + rule, pill rows, no door art
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Lock");
    canvas_draw_line(canvas, 4, 15, 59, 15);
    canvas_set_font(canvas, FontSecondary);

    const uint8_t count = desktop_lock_menu_visible_count(m);
    for(size_t i = 0; i < count; ++i) {
        const char* str = NULL;

        if(i == DesktopLockMenuIndexLock) {
            str = "Lock";
        } else if(i == DesktopLockMenuIndexStealth) {
            if(m->stealth_mode) {
                str = "Unmute";
            } else {
                str = "Mute";
            }
        } else if(i == DesktopLockMenuIndexDummy) { //-V547
            str = "Default Mode";
        }

        const int32_t y = 22 + (int32_t)i * 16;
        if(m->idx == i) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 3, y, 58, 15, 4);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        if(str) //-V547
            canvas_draw_str_aligned(canvas, 8, y + 7, AlignLeft, AlignCenter, str);
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

View* desktop_lock_menu_get_view(DesktopLockMenuView* lock_menu) {
    furi_assert(lock_menu);
    return lock_menu->view;
}

bool desktop_lock_menu_input_callback(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    DesktopLockMenuView* lock_menu = context;
    uint8_t idx = 0;
    bool consumed = false;
    bool dummy_mode = false;
    bool stealth_mode = false;
    bool update = false;

    with_view_model(
        lock_menu->view,
        DesktopLockMenuViewModel * model,
        {
            const uint8_t count = desktop_lock_menu_visible_count(model);
            if((event->type == InputTypeShort) || (event->type == InputTypeRepeat)) {
                if(event->key == InputKeyUp) {
                    if(model->idx == 0) {
                        model->idx = count - 1;
                    } else {
                        model->idx = CLAMP(model->idx - 1, count - 1, 0);
                    }
                    update = true;
                    consumed = true;
                } else if(event->key == InputKeyDown) {
                    if(model->idx >= count - 1) {
                        model->idx = 0;
                    } else {
                        model->idx = CLAMP(model->idx + 1, count - 1, 0);
                    }
                    update = true;
                    consumed = true;
                }
            }
            idx = model->idx;
            dummy_mode = model->dummy_mode;
            stealth_mode = model->stealth_mode;
        },
        update);

    if(event->key == InputKeyOk) {
        if(idx == DesktopLockMenuIndexLock) {
            if(event->type == InputTypeShort) {
                lock_menu->callback(DesktopLockMenuEventLock, lock_menu->context);
            }
        } else if(idx == DesktopLockMenuIndexStealth) {
            if((stealth_mode == false) && (event->type == InputTypeShort)) {
                lock_menu->callback(DesktopLockMenuEventStealthModeOn, lock_menu->context);
            } else if((stealth_mode == true) && (event->type == InputTypeShort)) {
                lock_menu->callback(DesktopLockMenuEventStealthModeOff, lock_menu->context);
            }
        } else if(idx == DesktopLockMenuIndexDummy) {
            // Exit-only: entering Dummy Mode is no longer offered
            if((dummy_mode == true) && (event->type == InputTypeShort)) {
                lock_menu->callback(DesktopLockMenuEventDummyModeOff, lock_menu->context);
            }
        }
        consumed = true;
    }

    return consumed;
}

DesktopLockMenuView* desktop_lock_menu_alloc(void) {
    DesktopLockMenuView* lock_menu = malloc(sizeof(DesktopLockMenuView));
    lock_menu->view = view_alloc();
    view_allocate_model(lock_menu->view, ViewModelTypeLocking, sizeof(DesktopLockMenuViewModel));
    view_set_context(lock_menu->view, lock_menu);
    view_set_orientation(lock_menu->view, ViewOrientationVertical);
    view_set_draw_callback(lock_menu->view, (ViewDrawCallback)desktop_lock_menu_draw_callback);
    view_set_input_callback(lock_menu->view, desktop_lock_menu_input_callback);

    return lock_menu;
}

void desktop_lock_menu_free(DesktopLockMenuView* lock_menu_view) {
    furi_assert(lock_menu_view);

    view_free(lock_menu_view->view);
    free(lock_menu_view);
}
