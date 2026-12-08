#include <furi.h>
#include <string.h>

#include "desktop_view_locked.h"
#include "desktop_view_main.h"

#define LOCK_DELAY_MS          744 // Match the stock lock animation delay.
#define LOCKED_HINT_TIMEOUT_MS 1000

#define UNLOCK_CNT         (3)
#define UNLOCK_RST_TIMEOUT (600)

struct DesktopViewLocked {
    View* view;
    DesktopViewLockedCallback callback;
    void* context;

    FuriTimer* timer;
    uint8_t lock_count;
    uint32_t lock_lastpress;
};

typedef enum {
    DesktopViewLockedStateUnlocked,
    DesktopViewLockedStateLocked,
    DesktopViewLockedStateLocking,
    DesktopViewLockedStateLockedHintShown,
} DesktopViewLockedState;

typedef struct {
    bool pin_locked;
    DesktopViewLockedState view_state;
    uint16_t clock_stamp;
    DesktopLockStyle style;
    char message[DESKTOP_LOCK_MESSAGE_MAX];
} DesktopViewLockedModel;

void desktop_view_locked_set_look(
    DesktopViewLocked* locked_view,
    DesktopLockStyle style,
    const char* message) {
    furi_assert(locked_view);
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    const bool update = model->style != style ||
                        strcmp(model->message, message ? message : "") != 0;
    model->style = style;
    strlcpy(model->message, message ? message : "", sizeof(model->message));
    view_commit_model(locked_view->view, update);
}

// Matches the launcher: wide lock screen when the launcher is wide. The view
// dispatcher reads the orientation on the next switch, so call this before
// switching to the lock view.
void desktop_view_locked_set_horizontal(DesktopViewLocked* locked_view, bool horizontal) {
    furi_assert(locked_view);
    view_set_orientation(
        locked_view->view, horizontal ? ViewOrientationHorizontal : ViewOrientationVertical);
}

void desktop_view_locked_set_callback(
    DesktopViewLocked* locked_view,
    DesktopViewLockedCallback callback,
    void* context) {
    furi_assert(locked_view);
    furi_assert(callback);
    locked_view->callback = callback;
    locked_view->context = context;
}

static void locked_view_timer_callback(void* context) {
    DesktopViewLocked* locked_view = context;
    locked_view->callback(DesktopLockedEventUpdate, locked_view->context);
}

static void desktop_view_locked_update_hint_icon_timeout(DesktopViewLocked* locked_view) {
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    const bool change_state = (model->view_state == DesktopViewLockedStateLocked) &&
                              !model->pin_locked;
    if(change_state) {
        model->view_state = DesktopViewLockedStateLockedHintShown;
    }
    view_commit_model(locked_view->view, change_state);
    furi_timer_start(locked_view->timer, furi_ms_to_ticks(LOCKED_HINT_TIMEOUT_MS));
}

bool desktop_view_locked_update(DesktopViewLocked* locked_view) {
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    const bool timed_out = model->view_state == DesktopViewLockedStateLocking ||
                           model->view_state == DesktopViewLockedStateLockedHintShown;
    if(timed_out) {
        model->view_state = DesktopViewLockedStateLocked;
    }
    view_commit_model(locked_view->view, timed_out);
    return timed_out;
}

void desktop_view_locked_update_clock(DesktopViewLocked* locked_view) {
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    const bool update = model->view_state != DesktopViewLockedStateUnlocked &&
                        desktop_main_clock_tick(&model->clock_stamp);
    view_commit_model(locked_view->view, update);
}

static void desktop_view_locked_draw(Canvas* canvas, void* model) {
    const DesktopViewLockedModel* locked = model;
    // The unlock hint appears only briefly after a key press
    const bool show_hint = locked->view_state == DesktopViewLockedStateLockedHintShown;
    desktop_main_draw_saver(canvas, show_hint ? "Back x3" : NULL, locked->style, locked->message);
}

View* desktop_view_locked_get_view(DesktopViewLocked* locked_view) {
    furi_assert(locked_view);
    return locked_view->view;
}

static bool desktop_view_locked_input(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    const uint32_t press_time = furi_get_tick();
    DesktopViewLocked* locked_view = context;
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    const DesktopViewLockedState view_state = model->view_state;
    const bool pin_locked = model->pin_locked;
    view_commit_model(locked_view->view, false);

    if(view_state == DesktopViewLockedStateUnlocked) {
        return false;
    } else if(view_state == DesktopViewLockedStateLocked && pin_locked) {
        locked_view->callback(DesktopLockedEventShowPinInput, locked_view->context);
    } else if(
        view_state == DesktopViewLockedStateLocked ||
        view_state == DesktopViewLockedStateLockedHintShown) {
        if(press_time - locked_view->lock_lastpress > UNLOCK_RST_TIMEOUT) {
            locked_view->lock_lastpress = press_time;
            locked_view->lock_count = 0;
        }

        desktop_view_locked_update_hint_icon_timeout(locked_view);

        if(event->key == InputKeyBack) {
            if(event->type == InputTypeShort) {
                locked_view->lock_lastpress = press_time;
                locked_view->lock_count++;
                if(locked_view->lock_count == UNLOCK_CNT) {
                    locked_view->callback(DesktopLockedEventUnlocked, locked_view->context);
                }
            }
        } else {
            locked_view->lock_count = 0;
        }

        locked_view->lock_lastpress = press_time;
    }

    return true;
}

DesktopViewLocked* desktop_view_locked_alloc(void) {
    DesktopViewLocked* locked_view = malloc(sizeof(DesktopViewLocked));
    locked_view->view = view_alloc();
    locked_view->timer =
        furi_timer_alloc(locked_view_timer_callback, FuriTimerTypeOnce, locked_view);

    view_allocate_model(locked_view->view, ViewModelTypeLocking, sizeof(DesktopViewLockedModel));
    view_set_context(locked_view->view, locked_view);
    view_set_orientation(locked_view->view, ViewOrientationVertical);
    view_set_draw_callback(locked_view->view, desktop_view_locked_draw);
    view_set_input_callback(locked_view->view, desktop_view_locked_input);

    return locked_view;
}

void desktop_view_locked_free(DesktopViewLocked* locked_view) {
    furi_assert(locked_view);
    furi_timer_free(locked_view->timer);
    view_free(locked_view->view);
    free(locked_view);
}

void desktop_view_locked_start_delay(DesktopViewLocked* locked_view) {
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    furi_assert(model->view_state == DesktopViewLockedStateLocked);
    model->view_state = DesktopViewLockedStateLocking;
    view_commit_model(locked_view->view, true);
    furi_timer_start(locked_view->timer, furi_ms_to_ticks(LOCK_DELAY_MS));
}

void desktop_view_locked_lock(DesktopViewLocked* locked_view, bool pin_locked) {
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    furi_assert(model->view_state == DesktopViewLockedStateUnlocked);
    model->view_state = DesktopViewLockedStateLocked;
    model->pin_locked = pin_locked;
    view_commit_model(locked_view->view, true);
}

void desktop_view_locked_unlock(DesktopViewLocked* locked_view) {
    furi_timer_stop(locked_view->timer);
    locked_view->lock_count = 0;
    DesktopViewLockedModel* model = view_get_model(locked_view->view);
    model->view_state = DesktopViewLockedStateUnlocked;
    model->pin_locked = false;
    view_commit_model(locked_view->view, false);
}
