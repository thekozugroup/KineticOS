// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Torch: portrait light, tone and LED marker. Clean-room implementation.
#include "kinetic_torch.h"

#include <furi_hal_gpio.h>
#include <furi_hal_resources.h>
#include <furi_hal_speaker.h>
#include <notification/notification_messages.h>
#include <string.h>

/* Input poll period. Short enough for a crisp strobe and SOS. */
#define KINETIC_TORCH_POLL_MS 10

#define KINETIC_TORCH_STROBE_PERIOD_MS 200
#define KINETIC_TORCH_STROBE_ON_MS     60
#define KINETIC_TORCH_SOS_UNIT_MS      200
#define KINETIC_TORCH_SPEAKER_WAIT_MS  500
#define KINETIC_TORCH_TONE_VOLUME      1.0f

/* ---- preset tables ---- */

const uint32_t kinetic_torch_tone_hz[KINETIC_TORCH_TONE_COUNT] = {440, 1000, 2000, 3000, 4000};
const char* const kinetic_torch_tone_names[KINETIC_TORCH_TONE_COUNT] =
    {"A4", "Test", "Ping", "Finder", "High"};
const char* const kinetic_torch_led_names[KINETIC_TORCH_LED_COUNT] =
    {"White", "Red", "Green", "Blue", "Amber"};
const char* const kinetic_torch_pattern_names[KineticTorchPatternCount] = {
    "Steady",
    "Strobe",
    "SOS"};

/* SOS in Morse units: dot 1, dash 3, symbol gap 1, letter gap 3, word gap 7. */
static const char kinetic_torch_sos[] = "10101000111011101110001010100000000";
#define KINETIC_TORCH_SOS_UNITS (sizeof(kinetic_torch_sos) - 1)

/* ---- RGB LED sequences ---- */

/* Green at a lower level mixes with full red into amber. */
static const NotificationMessage kinetic_torch_green_amber = {
    .type = NotificationMessageTypeLedGreen,
    .data.led.value = 0x50,
};

static const NotificationSequence kinetic_torch_seq_white = {
    &message_red_255,
    &message_green_255,
    &message_blue_255,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence kinetic_torch_seq_amber = {
    &message_red_255,
    &kinetic_torch_green_amber,
    &message_blue_0,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence* const kinetic_torch_led_sequences[KINETIC_TORCH_LED_COUNT] = {
    &kinetic_torch_seq_white,
    &sequence_set_only_red_255,
    &sequence_set_only_green_255,
    &sequence_set_only_blue_255,
    &kinetic_torch_seq_amber,
};

/* ---- time helpers ---- */

static uint32_t kinetic_torch_ms_since(uint32_t start_tick) {
    uint32_t ticks = furi_get_tick() - start_tick;
    uint32_t freq = furi_kernel_get_tick_frequency();
    if(freq == 0) return ticks;
    /* 32-bit only: split whole seconds from the remainder to avoid overflow. */
    return (ticks / freq) * 1000u + ((ticks % freq) * 1000u) / freq;
}

static bool kinetic_torch_pattern_lit(KineticTorchPattern pattern, uint32_t elapsed_ms) {
    switch(pattern) {
    case KineticTorchPatternStrobe:
        return (elapsed_ms % KINETIC_TORCH_STROBE_PERIOD_MS) < KINETIC_TORCH_STROBE_ON_MS;
    case KineticTorchPatternSos:
        return kinetic_torch_sos
                   [(elapsed_ms / KINETIC_TORCH_SOS_UNIT_MS) % KINETIC_TORCH_SOS_UNITS] == '1';
    case KineticTorchPatternSteady:
    case KineticTorchPatternCount:
    default:
        return true;
    }
}

/* ---- light (state locked by the caller) ---- */

static void kinetic_torch_light_output(KineticTorchApp* app, bool lit) {
    furi_hal_gpio_write(&gpio_ext_pa7, lit);
    notification_message(app->notification, lit ? &kinetic_torch_seq_white : &sequence_reset_rgb);
    app->state.light_lit = lit;
}

static void kinetic_torch_light_start(KineticTorchApp* app) {
    if(!app->backlight_enforced) {
        notification_message(app->notification, &sequence_display_backlight_enforce_on);
        app->backlight_enforced = true;
    }
    furi_hal_gpio_write(&gpio_ext_pa7, false);
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
    app->light_start_tick = furi_get_tick();
    app->state.light_on = true;
    kinetic_torch_light_output(app, true);
}

static void kinetic_torch_light_stop(KineticTorchApp* app) {
    if(app->state.light_on) {
        furi_hal_gpio_write(&gpio_ext_pa7, false);
        notification_message(app->notification, &sequence_reset_rgb);
    }
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    if(app->backlight_enforced) {
        notification_message(app->notification, &sequence_display_backlight_enforce_auto);
        app->backlight_enforced = false;
    }
    app->state.light_on = false;
    app->state.light_lit = false;
}

/* Advances strobe and SOS. Returns true when the screen needs a redraw. */
static bool kinetic_torch_light_tick(KineticTorchApp* app) {
    if(!app->state.light_on) return false;
    bool lit = kinetic_torch_pattern_lit(
        app->state.pattern, kinetic_torch_ms_since(app->light_start_tick));
    if(lit == app->state.light_lit) return false;
    kinetic_torch_light_output(app, lit);
    return true;
}

/* ---- tone (state locked by the caller) ---- */

static void kinetic_torch_tone_start(KineticTorchApp* app) {
    if(!app->speaker_held) {
        if(!furi_hal_speaker_acquire(KINETIC_TORCH_SPEAKER_WAIT_MS)) {
            app->state.tone_busy = true;
            app->state.tone_on = false;
            return;
        }
        app->speaker_held = true;
    }
    app->state.tone_busy = false;
    app->state.tone_on = true;
    furi_hal_speaker_start(
        (float)kinetic_torch_tone_hz[app->state.tone_index % KINETIC_TORCH_TONE_COUNT],
        KINETIC_TORCH_TONE_VOLUME);
}

static void kinetic_torch_tone_stop(KineticTorchApp* app) {
    if(app->speaker_held) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
        app->speaker_held = false;
    }
    app->state.tone_on = false;
}

/* ---- LED (state locked by the caller) ---- */

static void kinetic_torch_led_apply(KineticTorchApp* app) {
    if(app->state.led_on) {
        notification_message(
            app->notification,
            kinetic_torch_led_sequences[app->state.led_index % KINETIC_TORCH_LED_COUNT]);
    } else {
        notification_message(app->notification, &sequence_reset_rgb);
    }
}

/* Turns every output off: on a mode change and on exit. */
static void kinetic_torch_all_off(KineticTorchApp* app) {
    kinetic_torch_light_stop(app);
    kinetic_torch_tone_stop(app);
    app->state.tone_busy = false;
    if(app->state.led_on) {
        app->state.led_on = false;
        kinetic_torch_led_apply(app);
    }
}

/* ---- input ---- */

static uint8_t kinetic_torch_step(uint8_t value, uint8_t count, bool up) {
    return up ? (uint8_t)((value + 1) % count) : (uint8_t)((value + count - 1) % count);
}

/* Returns true when the app should exit. */
static bool kinetic_torch_handle_input(KineticTorchApp* app, const InputEvent* event) {
    KineticTorchState* state = &app->state;
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(press && event->key == InputKeyBack) return true;

    if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        kinetic_torch_all_off(app);
        state->mode = (KineticTorchMode)kinetic_torch_step(
            (uint8_t)state->mode, KineticTorchModeCount, event->key == InputKeyRight);
        return false;
    }

    const bool vertical = event->key == InputKeyUp || event->key == InputKeyDown;
    const bool up = event->key == InputKeyUp;

    switch(state->mode) {
    case KineticTorchModeLight:
        if(press && event->key == InputKeyOk) {
            if(state->light_on) {
                kinetic_torch_light_stop(app);
            } else {
                kinetic_torch_light_start(app);
            }
        } else if(press && vertical) {
            state->pattern = (KineticTorchPattern)kinetic_torch_step(
                (uint8_t)state->pattern, KineticTorchPatternCount, up);
            if(state->light_on) {
                /* Restart the pattern so a strobe or SOS begins lit. */
                app->light_start_tick = furi_get_tick();
                kinetic_torch_light_output(app, true);
            }
        }
        break;
    case KineticTorchModeTone:
        if(press && event->key == InputKeyOk) {
            if(state->tone_on) {
                kinetic_torch_tone_stop(app);
            } else {
                kinetic_torch_tone_start(app);
            }
        } else if(step && vertical) {
            state->tone_index =
                kinetic_torch_step(state->tone_index, KINETIC_TORCH_TONE_COUNT, up);
            if(state->tone_on) kinetic_torch_tone_start(app);
        }
        break;
    case KineticTorchModeLed:
        if(press && event->key == InputKeyOk) {
            state->led_on = !state->led_on;
            kinetic_torch_led_apply(app);
        } else if(step && vertical) {
            state->led_index = kinetic_torch_step(state->led_index, KINETIC_TORCH_LED_COUNT, up);
            if(state->led_on) kinetic_torch_led_apply(app);
        }
        break;
    case KineticTorchModeCount:
    default:
        state->mode = KineticTorchModeLight;
        break;
    }
    return false;
}

/* ---- view port callbacks ---- */

static void kinetic_torch_draw_callback(Canvas* canvas, void* context) {
    KineticTorchApp* app = context;
    KineticTorchState snapshot;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snapshot = app->state;
    furi_mutex_release(app->mutex);
    kinetic_torch_draw(canvas, &snapshot);
}

static void kinetic_torch_input_callback(InputEvent* event, void* context) {
    KineticTorchApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- entry point ---- */

int32_t kinetic_torch_app(void* p) {
    UNUSED(p);
    KineticTorchApp* app = malloc(sizeof(KineticTorchApp));
    memset(app, 0, sizeof(*app));
    app->state.mode = KineticTorchModeLight;
    app->state.pattern = KineticTorchPatternSteady;
    app->state.tone_index = 2; /* 2000 Hz ping. */

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->notification = furi_record_open(RECORD_NOTIFICATION);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_torch_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_torch_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        bool dirty = false;
        if(furi_message_queue_get(app->queue, &event, KINETIC_TORCH_POLL_MS) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            exit = kinetic_torch_handle_input(app, &event);
            furi_mutex_release(app->mutex);
            dirty = true;
        }
        if(!exit) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            dirty |= kinetic_torch_light_tick(app);
            furi_mutex_release(app->mutex);
        }
        if(dirty) view_port_update(app->view_port);
    }

    /* Restore every output: backlight auto, speaker released, LED off, pin A7 analog. */
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    kinetic_torch_all_off(app);
    furi_mutex_release(app->mutex);
    notification_message_block(app->notification, &sequence_reset_rgb);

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
