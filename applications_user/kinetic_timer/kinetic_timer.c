// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Timer: portrait countdown and metronome. Clean-room implementation.
#include "kinetic_timer.h"

#include <notification/notification_messages.h>
#include <string.h>

/* Input poll period. The metronome polls faster to keep beats tight. */
#define KINETIC_TIMER_POLL_MS     20
#define KINETIC_METRONOME_POLL_MS 5

#define KINETIC_TIMER_ALARM_PERIOD_MS 1000
#define KINETIC_METRONOME_PULSE_MS    100

/* Hold Up or Down on the Ready screen to jump between these lengths. */
static const uint32_t kinetic_timer_presets_s[] =
    {60, 180, 300, 600, 900, 1200, 1800, 2700, 3600, 5400};
#define KINETIC_TIMER_PRESET_COUNT \
    (sizeof(kinetic_timer_presets_s) / sizeof(kinetic_timer_presets_s[0]))

/* ---- notification sequences ---- */

/* One alarm burst: tone, buzz and a backlight blink that ends lit. */
static const NotificationSequence kinetic_timer_seq_alarm = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_note_c7,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_display_backlight_off,
    &message_delay_250,
    &message_display_backlight_on,
    NULL,
};

static const NotificationSequence kinetic_timer_seq_quiet = {
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

static const NotificationMessage kinetic_timer_click_accent = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound = {.frequency = 2093.0f, .volume = 1.0f},
};

static const NotificationMessage kinetic_timer_click_beat = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound = {.frequency = 1568.0f, .volume = 0.7f},
};

/* Short click with a subtle haptic tick. */
static const NotificationSequence kinetic_timer_seq_accent = {
    &kinetic_timer_click_accent,
    &message_vibro_on,
    &message_delay_25,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence kinetic_timer_seq_beat = {
    &kinetic_timer_click_beat,
    &message_vibro_on,
    &message_delay_10,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

/* ---- time helpers ---- */

static uint32_t kinetic_timer_ticks_to_ms(uint32_t ticks) {
    uint32_t freq = furi_kernel_get_tick_frequency();
    if(freq == 0) return ticks;
    /* 32-bit only: split whole seconds from the remainder to avoid overflow. */
    return (ticks / freq) * 1000u + ((ticks % freq) * 1000u) / freq;
}

static uint32_t kinetic_timer_ms_since(uint32_t start_tick) {
    return kinetic_timer_ticks_to_ms(furi_get_tick() - start_tick);
}

/* Whole seconds shown for a remaining time, rounded up so 0 only shows at the end. */
static uint32_t kinetic_timer_shown_s(uint32_t remaining_ms) {
    return (remaining_ms + 999u) / 1000u;
}

/* ---- countdown (state locked by the caller) ---- */

static uint32_t kinetic_countdown_left_ms(const KineticCountdown* countdown) {
    int32_t diff = (int32_t)(countdown->end_tick - furi_get_tick());
    if(diff <= 0) return 0;
    return kinetic_timer_ticks_to_ms((uint32_t)diff);
}

static void kinetic_countdown_reset(KineticTimerApp* app) {
    KineticCountdown* countdown = &app->state.countdown;
    if(countdown->phase == KineticCountdownDone) {
        notification_message(app->notification, &kinetic_timer_seq_quiet);
    }
    countdown->phase = KineticCountdownReady;
    countdown->remaining_ms = countdown->duration_s * 1000u;
}

static void kinetic_countdown_start(KineticCountdown* countdown) {
    if(countdown->remaining_ms == 0) countdown->remaining_ms = countdown->duration_s * 1000u;
    countdown->end_tick = furi_get_tick() + furi_ms_to_ticks(countdown->remaining_ms);
    countdown->phase = KineticCountdownRunning;
}

static void kinetic_countdown_pause(KineticCountdown* countdown) {
    countdown->remaining_ms = kinetic_countdown_left_ms(countdown);
    countdown->phase = KineticCountdownPaused;
}

/* 10 s steps under 1 min, 30 s steps under 5 min, 1 min steps above. */
static uint32_t kinetic_countdown_step(uint32_t seconds, bool up) {
    if(up) {
        if(seconds < 60u) {
            seconds += 10u;
        } else if(seconds < 300u) {
            seconds += 30u;
        } else {
            seconds += 60u;
        }
        return seconds > KINETIC_TIMER_MAX_S ? KINETIC_TIMER_MAX_S : seconds;
    }
    if(seconds <= 60u) {
        return seconds >= KINETIC_TIMER_MIN_S + 10u ? seconds - 10u : KINETIC_TIMER_MIN_S;
    }
    return seconds <= 300u ? seconds - 30u : seconds - 60u;
}

static uint32_t kinetic_countdown_preset(uint32_t seconds, bool up) {
    if(up) {
        for(size_t i = 0; i < KINETIC_TIMER_PRESET_COUNT; i++) {
            if(kinetic_timer_presets_s[i] > seconds) return kinetic_timer_presets_s[i];
        }
        return seconds;
    }
    for(size_t i = KINETIC_TIMER_PRESET_COUNT; i > 0; i--) {
        if(kinetic_timer_presets_s[i - 1] < seconds) return kinetic_timer_presets_s[i - 1];
    }
    return seconds;
}

/* ---- metronome (state locked by the caller) ---- */

static uint32_t kinetic_metronome_period_ms(uint32_t bpm) {
    return 60000u / (bpm ? bpm : KINETIC_METRONOME_DEFAULT_BPM);
}

static void kinetic_metronome_start(KineticMetronome* metronome) {
    metronome->running = true;
    metronome->next_beat = 0;
    metronome->start_tick = furi_get_tick();
    metronome->beats_since_start = 0;
}

static void kinetic_metronome_stop(KineticMetronome* metronome) {
    metronome->running = false;
    metronome->pulse = false;
    metronome->beat = 0;
    metronome->next_beat = 0;
}

static void kinetic_metronome_set_bpm(KineticMetronome* metronome, int32_t delta) {
    int32_t bpm = (int32_t)metronome->bpm + delta;
    if(bpm < (int32_t)KINETIC_METRONOME_MIN_BPM) bpm = (int32_t)KINETIC_METRONOME_MIN_BPM;
    if(bpm > (int32_t)KINETIC_METRONOME_MAX_BPM) bpm = (int32_t)KINETIC_METRONOME_MAX_BPM;
    if((uint32_t)bpm == metronome->bpm) return;
    metronome->bpm = (uint32_t)bpm;
    if(metronome->running && metronome->beats_since_start > 0) {
        /* Keep the phase: the next beat lands one new period after the last one. */
        metronome->start_tick = metronome->pulse_tick;
        metronome->beats_since_start = 1;
    }
}

/* Plays a beat when one is due. Returns true when the screen needs a redraw. */
static bool kinetic_metronome_tick(KineticTimerApp* app) {
    KineticMetronome* metronome = &app->state.metronome;
    bool dirty = false;

    if(metronome->pulse &&
       kinetic_timer_ms_since(metronome->pulse_tick) >= KINETIC_METRONOME_PULSE_MS) {
        metronome->pulse = false;
        dirty = true;
    }
    if(!metronome->running) return dirty;

    const uint32_t period_ms = kinetic_metronome_period_ms(metronome->bpm);
    /* beats_since_start stays below bpm (rebased every minute), so this fits 32 bits. */
    const uint32_t due_ms = (metronome->beats_since_start * 60000u) / metronome->bpm;
    const uint32_t now = furi_get_tick();
    const int32_t late = (int32_t)(now - (metronome->start_tick + furi_ms_to_ticks(due_ms)));
    if(late < 0) return dirty;

    if((uint32_t)late > furi_ms_to_ticks(period_ms)) {
        /* Fell behind by more than a beat: restart the grid now. */
        metronome->start_tick = now;
        metronome->beats_since_start = 0;
    }

    metronome->beat = metronome->next_beat;
    notification_message(
        app->notification,
        metronome->beat == 0 ? &kinetic_timer_seq_accent : &kinetic_timer_seq_beat);
    metronome->next_beat = (uint8_t)((metronome->next_beat + 1u) % KINETIC_METRONOME_BEATS);
    metronome->beats_since_start++;
    if(metronome->beats_since_start >= metronome->bpm) {
        /* bpm beats span exactly one minute: rebase the grid without drift. */
        metronome->start_tick += furi_ms_to_ticks(60000u);
        metronome->beats_since_start -= metronome->bpm;
    }
    metronome->pulse = true;
    metronome->pulse_tick = now;
    return true;
}

/* Advances the countdown and the alarm. Returns true when the screen needs a redraw. */
static bool kinetic_countdown_tick(KineticTimerApp* app) {
    KineticCountdown* countdown = &app->state.countdown;

    if(countdown->phase == KineticCountdownRunning) {
        const uint32_t before = kinetic_timer_shown_s(countdown->remaining_ms);
        countdown->remaining_ms = kinetic_countdown_left_ms(countdown);
        if(countdown->remaining_ms > 0) {
            return kinetic_timer_shown_s(countdown->remaining_ms) != before;
        }
        /* Time is up: show the countdown, quiet the metronome, start the alarm. */
        countdown->phase = KineticCountdownDone;
        kinetic_metronome_stop(&app->state.metronome);
        app->state.mode = KineticTimerModeCountdown;
        notification_message(app->notification, &kinetic_timer_seq_alarm);
        countdown->alarm_tick = furi_get_tick();
        return true;
    }

    if(countdown->phase == KineticCountdownDone &&
       kinetic_timer_ms_since(countdown->alarm_tick) >= KINETIC_TIMER_ALARM_PERIOD_MS) {
        notification_message(app->notification, &kinetic_timer_seq_alarm);
        countdown->alarm_tick = furi_get_tick();
    }
    return false;
}

/* ---- input ---- */

static void kinetic_countdown_input(KineticTimerApp* app, const InputEvent* event) {
    KineticCountdown* countdown = &app->state.countdown;
    const bool press = event->type == InputTypeShort;
    const bool hold = event->type == InputTypeLong || event->type == InputTypeRepeat;

    if(event->key == InputKeyOk) {
        if(press) {
            switch(countdown->phase) {
            case KineticCountdownReady:
            case KineticCountdownPaused:
                kinetic_countdown_start(countdown);
                break;
            case KineticCountdownRunning:
                kinetic_countdown_pause(countdown);
                break;
            case KineticCountdownDone:
            default:
                kinetic_countdown_reset(app);
                break;
            }
        } else if(event->type == InputTypeLong && countdown->phase != KineticCountdownReady) {
            kinetic_countdown_reset(app);
        }
        return;
    }

    if(countdown->phase != KineticCountdownReady) return;
    if(event->key != InputKeyUp && event->key != InputKeyDown) return;

    const bool up = event->key == InputKeyUp;
    if(press) {
        countdown->duration_s = kinetic_countdown_step(countdown->duration_s, up);
    } else if(hold) {
        countdown->duration_s = kinetic_countdown_preset(countdown->duration_s, up);
    } else {
        return;
    }
    countdown->remaining_ms = countdown->duration_s * 1000u;
}

static void kinetic_metronome_input(KineticTimerApp* app, const InputEvent* event) {
    KineticMetronome* metronome = &app->state.metronome;
    const bool press = event->type == InputTypeShort;
    const bool hold = event->type == InputTypeLong || event->type == InputTypeRepeat;

    if(event->key == InputKeyOk && press) {
        if(metronome->running) {
            kinetic_metronome_stop(metronome);
        } else {
            kinetic_metronome_start(metronome);
        }
        return;
    }

    if(event->key != InputKeyUp && event->key != InputKeyDown) return;
    const int32_t sign = event->key == InputKeyUp ? 1 : -1;
    if(press) {
        kinetic_metronome_set_bpm(metronome, sign);
    } else if(hold) {
        kinetic_metronome_set_bpm(metronome, sign * 5);
    }
}

/* Returns true when the app should exit. */
static bool kinetic_timer_handle_input(KineticTimerApp* app, const InputEvent* event) {
    KineticTimerState* state = &app->state;
    const bool press = event->type == InputTypeShort;
    const bool alarm = state->countdown.phase == KineticCountdownDone;

    if(press && event->key == InputKeyBack) {
        /* Back silences a ringing alarm before it can close the app. */
        if(alarm) {
            kinetic_countdown_reset(app);
            return false;
        }
        return true;
    }

    if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        if(!alarm) {
            /* Two modes, so either direction switches to the other one. */
            state->mode = (KineticTimerMode)((state->mode + 1) % KineticTimerModeCount);
        }
        return false;
    }

    if(state->mode == KineticTimerModeMetronome) {
        kinetic_metronome_input(app, event);
    } else {
        kinetic_countdown_input(app, event);
    }
    return false;
}

/* ---- view port callbacks ---- */

static void kinetic_timer_draw_callback(Canvas* canvas, void* context) {
    KineticTimerApp* app = context;
    KineticTimerState snapshot;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snapshot = app->state;
    furi_mutex_release(app->mutex);
    kinetic_timer_draw(canvas, &snapshot);
}

static void kinetic_timer_input_callback(InputEvent* event, void* context) {
    KineticTimerApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- entry point ---- */

int32_t kinetic_timer_app(void* p) {
    UNUSED(p);
    KineticTimerApp* app = malloc(sizeof(KineticTimerApp));
    memset(app, 0, sizeof(*app));
    app->state.mode = KineticTimerModeCountdown;
    app->state.countdown.phase = KineticCountdownReady;
    app->state.countdown.duration_s = KINETIC_TIMER_DEFAULT_S;
    app->state.countdown.remaining_ms = KINETIC_TIMER_DEFAULT_S * 1000u;
    app->state.metronome.bpm = KINETIC_METRONOME_DEFAULT_BPM;

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->notification = furi_record_open(RECORD_NOTIFICATION);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_timer_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_timer_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        const uint32_t poll_ms = app->state.metronome.running ? KINETIC_METRONOME_POLL_MS :
                                                                KINETIC_TIMER_POLL_MS;
        bool dirty = false;
        if(furi_message_queue_get(app->queue, &event, poll_ms) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            exit = kinetic_timer_handle_input(app, &event);
            furi_mutex_release(app->mutex);
            dirty = true;
        }
        if(!exit) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            dirty |= kinetic_countdown_tick(app);
            dirty |= kinetic_metronome_tick(app);
            furi_mutex_release(app->mutex);
        }
        if(dirty) view_port_update(app->view_port);
    }

    /* Stop the speaker and vibro; nothing else is left running. */
    notification_message_block(app->notification, &kinetic_timer_seq_quiet);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_record_close(RECORD_NOTIFICATION);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
