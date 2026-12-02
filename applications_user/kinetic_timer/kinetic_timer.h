// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Timer: portrait countdown and metronome. Clean-room implementation.
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>

typedef enum {
    KineticTimerModeCountdown,
    KineticTimerModeMetronome,
    KineticTimerModeCount,
} KineticTimerMode;

typedef enum {
    KineticCountdownReady,
    KineticCountdownRunning,
    KineticCountdownPaused,
    KineticCountdownDone,
} KineticCountdownPhase;

#define KINETIC_TIMER_MIN_S     10u
#define KINETIC_TIMER_MAX_S     (99u * 60u)
#define KINETIC_TIMER_DEFAULT_S (5u * 60u)

#define KINETIC_METRONOME_MIN_BPM     40u
#define KINETIC_METRONOME_MAX_BPM     220u
#define KINETIC_METRONOME_DEFAULT_BPM 120u
#define KINETIC_METRONOME_BEATS       4u

typedef struct {
    KineticCountdownPhase phase;
    uint32_t duration_s; /* Set length. */
    uint32_t remaining_ms; /* Time left; kept current by the main loop. */
    uint32_t end_tick; /* Tick when a running countdown reaches zero. */
    uint32_t alarm_tick; /* Tick of the last alarm burst while Done. */
} KineticCountdown;

typedef struct {
    bool running;
    bool pulse; /* True for a short moment after each beat. */
    uint32_t bpm;
    uint8_t beat; /* Measure position of the last beat played, 0 = accent. */
    uint8_t next_beat; /* Measure position of the next beat. */
    uint32_t start_tick; /* Tick of beat 0 in the current tempo run. */
    uint32_t beats_since_start;
    uint32_t pulse_tick;
} KineticMetronome;

typedef struct {
    KineticTimerMode mode;
    KineticCountdown countdown;
    KineticMetronome metronome;
} KineticTimerState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    NotificationApp* notification;
    KineticTimerState state;
} KineticTimerApp;

/* Draws one full 64 x 128 portrait frame. */
void kinetic_timer_draw(Canvas* canvas, const KineticTimerState* state);
