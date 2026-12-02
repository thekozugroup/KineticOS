// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Macros: opt-in USB HID shortcut pad. Clean-room implementation.
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>

typedef enum {
    KineticMacroKindConsumer, /* Media key from the HID consumer page. */
    KineticMacroKindFixed, /* Keyboard chord with a fixed modifier. */
    KineticMacroKindHost, /* Keyboard chord whose modifier follows the Mac / PC mode. */
} KineticMacroKind;

typedef struct {
    const char* label;
    KineticMacroKind kind;
    uint16_t code; /* Consumer usage or keyboard usage. */
    uint16_t modifiers; /* KineticMacroKindFixed only. */
} KineticMacro;

#define KINETIC_MACROS_COUNT   8
#define KINETIC_MACROS_VISIBLE 4

extern const KineticMacro kinetic_macros[KINETIC_MACROS_COUNT];

typedef struct {
    uint32_t focus;
    uint32_t scroll; /* Index of the first visible row. */
    bool host_pc; /* false = Mac (Cmd), true = PC (Ctrl) for host-mode chords. */
    bool usb_ready; /* The HID interface was installed. */
    bool connected; /* Host has configured the HID device. */
    bool sent; /* A shortcut was sent; footer shows "Sent" until it times out. */
    uint32_t sent_tick; /* furi_get_tick() of the last send. */
} KineticMacrosState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    KineticMacrosState state;
} KineticMacrosApp;

/* True while the "Sent" result should still show in the footer. */
bool kinetic_macros_sent_visible(const KineticMacrosState* state);

/* Draws one full 64 x 128 portrait frame. */
void kinetic_macros_draw(Canvas* canvas, const KineticMacrosState* state);
