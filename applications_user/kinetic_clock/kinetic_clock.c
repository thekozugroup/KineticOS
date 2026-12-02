// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Clock: portrait clock and stopwatch. Clean-room implementation.
#include "kinetic_clock.h"

#include <string.h>

/* Redraw period. 100 ms keeps the stopwatch tenths live. */
#define KINETIC_CLOCK_REFRESH_MS 100

/* 99:59:59.9, the longest time the display can show. */
#define KINETIC_STOPWATCH_MAX_MS 359999900UL

/* ---- time helpers ---- */

static uint32_t kinetic_ticks_to_ms(uint32_t ticks) {
    uint32_t freq = furi_kernel_get_tick_frequency();
    if(freq == 0) return ticks;
    /* 32-bit only: split whole seconds from the remainder to avoid overflow. */
    uint32_t whole_s = ticks / freq;
    uint32_t rest_ms = ((ticks % freq) * 1000u) / freq;
    if(whole_s > KINETIC_STOPWATCH_MAX_MS / 1000u) return KINETIC_STOPWATCH_MAX_MS;
    return whole_s * 1000u + rest_ms;
}

uint32_t kinetic_stopwatch_elapsed_ms(const KineticStopwatch* stopwatch) {
    uint32_t total = stopwatch->banked_ms;
    if(stopwatch->running) {
        uint32_t run = kinetic_ticks_to_ms(furi_get_tick() - stopwatch->start_tick);
        total = run > KINETIC_STOPWATCH_MAX_MS - total ? KINETIC_STOPWATCH_MAX_MS : total + run;
    }
    if(total > KINETIC_STOPWATCH_MAX_MS) total = KINETIC_STOPWATCH_MAX_MS;
    return total;
}

LocaleTimeFormat kinetic_clock_time_format(const KineticClockState* state) {
    LocaleTimeFormat system = locale_get_time_format();
    if(!state->format_override) return system;
    return system == LocaleTimeFormat12h ? LocaleTimeFormat24h : LocaleTimeFormat12h;
}

/* ---- stopwatch actions (state locked by the caller) ---- */

static void kinetic_stopwatch_toggle(KineticStopwatch* stopwatch) {
    if(stopwatch->running) {
        stopwatch->banked_ms = kinetic_stopwatch_elapsed_ms(stopwatch);
        stopwatch->running = false;
    } else {
        stopwatch->start_tick = furi_get_tick();
        stopwatch->running = true;
    }
}

static void kinetic_stopwatch_lap(KineticStopwatch* stopwatch) {
    uint32_t now = kinetic_stopwatch_elapsed_ms(stopwatch);
    uint32_t lap = now >= stopwatch->lap_mark_ms ? now - stopwatch->lap_mark_ms : 0;
    for(size_t i = KINETIC_CLOCK_LAPS_SHOWN - 1; i > 0; i--) {
        stopwatch->laps_ms[i] = stopwatch->laps_ms[i - 1];
    }
    stopwatch->laps_ms[0] = lap;
    stopwatch->lap_mark_ms = now;
    if(stopwatch->lap_count < 999) stopwatch->lap_count++;
}

static void kinetic_stopwatch_reset(KineticStopwatch* stopwatch) {
    memset(stopwatch, 0, sizeof(*stopwatch));
}

/* ---- input ---- */

/* Returns true when the app should exit. */
static bool kinetic_clock_handle_input(KineticClockState* state, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool hold = event->type == InputTypeLong;

    if(press && event->key == InputKeyBack) return true;

    if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        /* Two modes, so either direction switches to the other one. */
        state->mode = event->key == InputKeyRight ?
                          (KineticClockMode)((state->mode + 1) % KineticClockModeCount) :
                          (KineticClockMode)((state->mode + KineticClockModeCount - 1) %
                                             KineticClockModeCount);
        return false;
    }

    if(state->mode == KineticClockModeClock) {
        if(press && event->key == InputKeyOk) state->format_override = !state->format_override;
        return false;
    }

    KineticStopwatch* stopwatch = &state->stopwatch;
    if(press && event->key == InputKeyOk) {
        kinetic_stopwatch_toggle(stopwatch);
    } else if(press && event->key == InputKeyUp) {
        if(stopwatch->running) kinetic_stopwatch_lap(stopwatch);
    } else if((hold && event->key == InputKeyOk) || (press && event->key == InputKeyDown)) {
        if(!stopwatch->running) kinetic_stopwatch_reset(stopwatch);
    }
    return false;
}

/* ---- view port callbacks ---- */

static void kinetic_clock_draw_callback(Canvas* canvas, void* context) {
    KineticClockApp* app = context;
    KineticClockState snapshot;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snapshot = app->state;
    furi_mutex_release(app->mutex);
    kinetic_clock_draw(canvas, &snapshot);
}

static void kinetic_clock_input_callback(InputEvent* event, void* context) {
    KineticClockApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- entry point ---- */

int32_t kinetic_clock_app(void* p) {
    UNUSED(p);
    KineticClockApp* app = malloc(sizeof(KineticClockApp));
    memset(app, 0, sizeof(*app));
    app->state.mode = KineticClockModeClock;

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_clock_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_clock_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        if(furi_message_queue_get(app->queue, &event, KINETIC_CLOCK_REFRESH_MS) ==
           FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            exit = kinetic_clock_handle_input(&app->state, &event);
            furi_mutex_release(app->mutex);
        }
        view_port_update(app->view_port);
    }

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
