#pragma once

#include "../../infrared_app_i.h"

/**
 * KineticOS done card for the portrait (64 x 128) popup: left-aligned result
 * title, centered check glyph, and the item name underneath. Auto-dismisses
 * after 1.5 s and reports InfraredCustomEventTypePopupClosed, like the stock
 * popups it replaces. A long name that does not fit is re-wrapped by the popup
 * module's portrait layout.
 */
static inline void
    infrared_scene_kinetic_show_done(InfraredApp* infrared, const char* result, const char* name) {
    Popup* popup = infrared->popup;

    popup_reset(popup);
    popup_set_header(popup, result, 4, 4, AlignLeft, AlignTop);
    popup_set_icon(popup, 20, 40, &I_KineticTagCheck_24x24);
    if(name && name[0] != '\0') {
        infrared_text_store_set(infrared, 1, "%s", name);
        popup_set_text(popup, infrared->text_store[1], 32, 74, AlignCenter, AlignTop);
    }
    popup_set_callback(popup, infrared_popup_closed_callback);
    popup_set_context(popup, infrared);
    popup_set_timeout(popup, 1500);
    popup_enable_timeout(popup);

    view_dispatcher_switch_to_view(infrared->view_dispatcher, InfraredViewPopup);
}
