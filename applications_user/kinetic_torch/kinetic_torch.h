// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Torch: portrait light, tone and LED marker. Clean-room implementation.
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>

typedef enum {
    KineticTorchModeLight,
    KineticTorchModeTone,
    KineticTorchModeLed,
    KineticTorchModeCount,
} KineticTorchMode;

typedef enum {
    KineticTorchPatternSteady,
    KineticTorchPatternStrobe,
    KineticTorchPatternSos,
    KineticTorchPatternCount,
} KineticTorchPattern;

#define KINETIC_TORCH_TONE_COUNT 5
#define KINETIC_TORCH_LED_COUNT  5

typedef struct {
    KineticTorchMode mode;

    /* Light */
    bool light_on;
    bool light_lit; /* Current phase of the pattern: true while the light is lit. */
    KineticTorchPattern pattern;

    /* Tone */
    bool tone_on;
    bool tone_busy; /* The speaker was held by another owner on the last try. */
    uint8_t tone_index;

    /* LED */
    bool led_on;
    uint8_t led_index;
} KineticTorchState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    NotificationApp* notification;
    KineticTorchState state;

    /* Hardware bookkeeping, main thread only. */
    bool backlight_enforced;
    bool speaker_held;
    uint32_t light_start_tick;
} KineticTorchApp;

/* Preset tables shared by the logic and the drawing. */
extern const uint32_t kinetic_torch_tone_hz[KINETIC_TORCH_TONE_COUNT];
extern const char* const kinetic_torch_tone_names[KINETIC_TORCH_TONE_COUNT];
extern const char* const kinetic_torch_led_names[KINETIC_TORCH_LED_COUNT];
extern const char* const kinetic_torch_pattern_names[KineticTorchPatternCount];

/* Draws one full 64 x 128 portrait frame. */
void kinetic_torch_draw(Canvas* canvas, const KineticTorchState* state);
