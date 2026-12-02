// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Macros: opt-in USB HID shortcut pad. Clean-room implementation.
//
// Nothing is sent on plug-in or on entry. Each shortcut goes out only when the
// user presses OK on it, and only while a host has configured the device.
#include "kinetic_macros.h"

#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <string.h>

#define KINETIC_MACROS_REFRESH_MS 100
#define KINETIC_MACROS_HOLD_MS    40 /* Key down time, long enough for every host to see it. */
#define KINETIC_MACROS_SENT_MS    1000

const KineticMacro kinetic_macros[KINETIC_MACROS_COUNT] = {
    {"Play/Pause", KineticMacroKindConsumer, HID_CONSUMER_PLAY_PAUSE, 0},
    {"Mute", KineticMacroKindConsumer, HID_CONSUMER_MUTE, 0},
    {"Vol +", KineticMacroKindConsumer, HID_CONSUMER_VOLUME_INCREMENT, 0},
    {"Vol -", KineticMacroKindConsumer, HID_CONSUMER_VOLUME_DECREMENT, 0},
    {"Lock Mac", KineticMacroKindFixed, HID_KEYBOARD_Q, KEY_MOD_LEFT_GUI | KEY_MOD_LEFT_CTRL},
    {"Lock PC", KineticMacroKindFixed, HID_KEYBOARD_L, KEY_MOD_LEFT_GUI},
    {"Copy", KineticMacroKindHost, HID_KEYBOARD_C, 0},
    {"Paste", KineticMacroKindHost, HID_KEYBOARD_V, 0},
};

bool kinetic_macros_sent_visible(const KineticMacrosState* state) {
    return state->sent && (furi_get_tick() - state->sent_tick) <
                              furi_ms_to_ticks(KINETIC_MACROS_SENT_MS);
}

/* Sends one shortcut as a press and release. Returns true when the host took it. */
static bool kinetic_macros_send(const KineticMacro* macro, bool host_pc) {
    if(!furi_hal_hid_is_connected()) return false;

    bool ok;
    if(macro->kind == KineticMacroKindConsumer) {
        ok = furi_hal_hid_consumer_key_press(macro->code);
        furi_delay_ms(KINETIC_MACROS_HOLD_MS);
        furi_hal_hid_consumer_key_release(macro->code);
        furi_hal_hid_consumer_key_release_all();
    } else {
        uint16_t modifiers = macro->modifiers;
        if(macro->kind == KineticMacroKindHost) {
            modifiers = host_pc ? KEY_MOD_LEFT_CTRL : KEY_MOD_LEFT_GUI;
        }
        const uint16_t chord = (uint16_t)(modifiers | macro->code);
        ok = furi_hal_hid_kb_press(chord);
        furi_delay_ms(KINETIC_MACROS_HOLD_MS);
        furi_hal_hid_kb_release(chord);
        furi_hal_hid_kb_release_all();
    }
    return ok;
}

/* ---- input (state locked by the caller) ---- */

typedef enum {
    KineticMacrosActionNone,
    KineticMacrosActionExit,
    KineticMacrosActionSend,
} KineticMacrosAction;

static void kinetic_macros_keep_in_view(KineticMacrosState* state) {
    if(state->focus < state->scroll) state->scroll = state->focus;
    if(state->focus >= state->scroll + KINETIC_MACROS_VISIBLE) {
        state->scroll = state->focus + 1 - KINETIC_MACROS_VISIBLE;
    }
}

static KineticMacrosAction
    kinetic_macros_handle_input(KineticMacrosState* state, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(press && event->key == InputKeyBack) return KineticMacrosActionExit;

    if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        state->host_pc = !state->host_pc;
    } else if(step && event->key == InputKeyUp) {
        state->focus = (state->focus + KINETIC_MACROS_COUNT - 1) % KINETIC_MACROS_COUNT;
        kinetic_macros_keep_in_view(state);
    } else if(step && event->key == InputKeyDown) {
        state->focus = (state->focus + 1) % KINETIC_MACROS_COUNT;
        kinetic_macros_keep_in_view(state);
    } else if(press && event->key == InputKeyOk) {
        return KineticMacrosActionSend;
    }
    return KineticMacrosActionNone;
}

/* ---- view port callbacks ---- */

static void kinetic_macros_draw_callback(Canvas* canvas, void* context) {
    KineticMacrosApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    kinetic_macros_draw(canvas, &app->state);
    furi_mutex_release(app->mutex);
}

static void kinetic_macros_input_callback(InputEvent* event, void* context) {
    KineticMacrosApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- entry point ---- */

int32_t kinetic_macros_app(void* p) {
    UNUSED(p);
    KineticMacrosApp* app = malloc(sizeof(KineticMacrosApp));
    memset(app, 0, sizeof(*app));

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    /* Switch USB to HID for this session and remember what to restore. */
    FuriHalUsbInterface* usb_prev = furi_hal_usb_get_config();
    furi_hal_usb_unlock();
    app->state.usb_ready = furi_hal_usb_set_config(&usb_hid, NULL);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_macros_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_macros_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        KineticMacrosAction action = KineticMacrosActionNone;
        uint32_t focus = 0;
        bool host_pc = false;

        if(furi_message_queue_get(app->queue, &event, KINETIC_MACROS_REFRESH_MS) ==
           FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            action = kinetic_macros_handle_input(&app->state, &event);
            focus = app->state.focus;
            host_pc = app->state.host_pc;
            furi_mutex_release(app->mutex);
        }

        if(action == KineticMacrosActionExit) {
            exit = true;
        } else if(action == KineticMacrosActionSend && app->state.usb_ready) {
            /* Sent outside the lock so the key hold never stalls drawing. */
            bool sent = kinetic_macros_send(&kinetic_macros[focus % KINETIC_MACROS_COUNT], host_pc);
            if(sent) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->state.sent = true;
                app->state.sent_tick = furi_get_tick();
                furi_mutex_release(app->mutex);
            }
        }

        bool connected = app->state.usb_ready && furi_hal_hid_is_connected();
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->state.connected = connected;
        if(app->state.sent && !kinetic_macros_sent_visible(&app->state)) app->state.sent = false;
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);

    /* Make sure no key is left held, then hand USB back. */
    if(app->state.usb_ready) {
        furi_hal_hid_kb_release_all();
        furi_hal_hid_consumer_key_release_all();
        furi_hal_usb_set_config(usb_prev, NULL);
    }

    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
