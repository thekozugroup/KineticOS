// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Clock: portrait clock and stopwatch. Clean-room implementation.
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <locale/locale.h>

typedef enum {
    KineticClockModeClock,
    KineticClockModeStopwatch,
    KineticClockModeCount,
} KineticClockMode;

#define KINETIC_CLOCK_LAPS_SHOWN 2

typedef struct {
    bool running;
    uint32_t start_tick; /* Tick when the current run segment began. */
    uint32_t banked_ms; /* Elapsed time from finished run segments. */
    uint32_t lap_mark_ms; /* Total elapsed time when the last lap was taken. */
    uint32_t lap_count;
    uint32_t laps_ms[KINETIC_CLOCK_LAPS_SHOWN]; /* [0] is the newest lap. */
} KineticStopwatch;

typedef struct {
    KineticClockMode mode;
    bool format_override; /* Flips the system 12h/24h choice for this app only. */
    KineticStopwatch stopwatch;
} KineticClockState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    KineticClockState state;
} KineticClockApp;

/* Total stopwatch time in milliseconds, capped at 99:59:59.9. */
uint32_t kinetic_stopwatch_elapsed_ms(const KineticStopwatch* stopwatch);

/* The 12h/24h format the clock shows, after the app override. */
LocaleTimeFormat kinetic_clock_time_format(const KineticClockState* state);

/* Draws one full 64 x 128 portrait frame. */
void kinetic_clock_draw(Canvas* canvas, const KineticClockState* state);
