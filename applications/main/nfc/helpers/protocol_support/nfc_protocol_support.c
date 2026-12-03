/**
 * @file nfc_protocol_support.c
 * @brief Common implementation of application-level protocol support.
 *
 * @see nfc_protocol_support_base.h
 * @see nfc_protocol_support_common.h
 */
#include "nfc_protocol_support.h"

#include "nfc/nfc_app_i.h"

#include "nfc_protocol_support_defs.h"
#include "nfc_protocol_support_gui_common.h"

/**
 * @brief Common scene entry handler.
 *
 * @param[in,out] instance pointer to the NFC application instance.
 */
typedef void (*NfcProtocolSupportCommonOnEnter)(NfcApp* instance);

/**
 * @brief Common scene custom event handler.
 *
 * @param[in,out] instance pointer to the NFC application instance.
 * @param[in] event custom event to be handled.
 * @returns true if the event was handled, false otherwise.
 */
typedef bool (*NfcProtocolSupportCommonOnEvent)(NfcApp* instance, SceneManagerEvent event);

/**
 * @brief Common scene exit handler.
 *
 * @param[in,out] instance pointer to the NFC application instance.
 */
typedef void (*NfcProtocolSupportCommonOnExit)(NfcApp* instance);

/**
 * @brief Structure containing common scene handler pointers.
 */
typedef struct {
    NfcProtocolSupportCommonOnEnter on_enter; /**< Pointer to the on_enter() function. */
    NfcProtocolSupportCommonOnEvent on_event; /**< Pointer to the on_event() function. */
    NfcProtocolSupportCommonOnExit on_exit; /**< Pointer to the on_exit() function. */
} NfcProtocolSupportCommonSceneBase;

static const NfcProtocolSupportCommonSceneBase nfc_protocol_support_scenes[];

// Interface functions
void nfc_protocol_support_on_enter(NfcProtocolSupportScene scene, void* context) {
    furi_assert(scene < NfcProtocolSupportSceneCount);
    furi_assert(context);

    NfcApp* instance = context;
    nfc_protocol_support_scenes[scene].on_enter(instance);
}

bool nfc_protocol_support_on_event(
    NfcProtocolSupportScene scene,
    void* context,
    SceneManagerEvent event) {
    furi_assert(scene < NfcProtocolSupportSceneCount);
    furi_assert(context);

    NfcApp* instance = context;
    return nfc_protocol_support_scenes[scene].on_event(instance, event);
}

void nfc_protocol_support_on_exit(NfcProtocolSupportScene scene, void* context) {
    furi_assert(scene < NfcProtocolSupportSceneCount);
    furi_assert(context);

    NfcApp* instance = context;
    nfc_protocol_support_scenes[scene].on_exit(instance);
}

bool nfc_protocol_support_has_feature(NfcProtocol protocol, NfcProtocolFeature feature) {
    return nfc_protocol_support[protocol]->features & feature;
}

// Common scene handlers
// SceneInfo
static void nfc_protocol_support_scene_info_on_enter(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    nfc_protocol_support[protocol]->scene_info.on_enter(instance);

    if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureMoreInfo)) {
        widget_add_button_element(
            instance->widget,
            GuiButtonTypeRight,
            "More",
            nfc_protocol_support_common_widget_callback,
            instance);
    }

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewWidget);
}

static bool nfc_protocol_support_scene_info_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeRight) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneMoreInfo);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // If the card could not be parsed, return to the respective menu
        if(!scene_manager_get_scene_state(instance->scene_manager, NfcSceneSupportedCard)) {
            const uint32_t scenes[] = {NfcSceneSavedMenu, NfcSceneReadMenu};
            consumed = scene_manager_search_and_switch_to_previous_scene_one_of(
                instance->scene_manager, scenes, COUNT_OF(scenes));
            // KineticOS Card Found opens Info directly; with no menu below, Back pops to it.
            if(!instance->kinetic_read) consumed = true;
        }
    }

    return consumed;
}

static void nfc_protocol_support_scene_info_on_exit(NfcApp* instance) {
    widget_reset(instance->widget);
}

// SceneMoreInfo
static void nfc_protocol_support_scene_more_info_on_enter(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    nfc_protocol_support[protocol]->scene_more_info.on_enter(instance);
}

static bool
    nfc_protocol_support_scene_more_info_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    consumed = nfc_protocol_support[protocol]->scene_more_info.on_event(instance, event);

    return consumed;
}

static void nfc_protocol_support_scene_more_info_on_exit(NfcApp* instance) {
    text_box_reset(instance->text_box);
    widget_reset(instance->widget);
    furi_string_reset(instance->text_box_store);
}

// SceneRead
static void nfc_protocol_support_scene_read_show_kinetic(NfcApp* instance) {
    // Portrait "Reading" screen while the same poller runs below.
    KineticStatus* status = instance->kinetic_status;
    kinetic_status_reset(status);
    kinetic_status_set_title(status, "Reading");
    kinetic_status_set_chip(status, "Found", true);
    kinetic_status_set_icon(status, &I_KineticTagCard_24x24);
    kinetic_status_set_text(status, "Don't move");
    kinetic_status_set_detail(status, "Keep the card\non the back");
    kinetic_status_set_animation(status, KineticStatusAnimationPulse);
    kinetic_status_set_footer(status, NULL, &I_KineticActionCancel_12x12);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewKineticStatus);
}

static void nfc_protocol_support_scene_read_on_enter(NfcApp* instance) {
    if(instance->kinetic_read) {
        nfc_protocol_support_scene_read_show_kinetic(instance);
    } else {
        popup_set_header(instance->popup, "Don't move", 85, 27, AlignCenter, AlignTop);
        popup_set_icon(instance->popup, 12, 23, &A_Loading_24);
        view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewPopup);
    }

    const NfcProtocol protocol = nfc_detected_protocols_get_selected(instance->detected_protocols);
    instance->poller = nfc_poller_alloc(instance->nfc, protocol);
    //nfc_supported_cards_load_cache(instance->nfc_supported_cards);

    // Start poller with the appropriate callback
    nfc_protocol_support[protocol]->scene_read.on_enter(instance);

    nfc_blink_read_start(instance);
}

static bool nfc_protocol_support_scene_read_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventPollerSuccess) {
            nfc_poller_stop(instance->poller);
            nfc_poller_free(instance->poller);
            notification_message(instance->notifications, &sequence_success);
            scene_manager_next_scene(instance->scene_manager, NfcSceneReadSuccess);
            dolphin_deed(DolphinDeedNfcReadSuccess);
            consumed = true;
        } else if(event.event == NfcCustomEventPollerIncomplete) {
            nfc_poller_stop(instance->poller);
            nfc_poller_free(instance->poller);
            bool card_read = nfc_supported_cards_read(
                instance->nfc_supported_cards, instance->nfc_device, instance->nfc);
            if(card_read) {
                notification_message(instance->notifications, &sequence_success);
                scene_manager_next_scene(instance->scene_manager, NfcSceneReadSuccess);
                dolphin_deed(DolphinDeedNfcReadSuccess);
                consumed = true;
            } else {
                const NfcProtocol protocol =
                    nfc_detected_protocols_get_selected(instance->detected_protocols);
                consumed = nfc_protocol_support[protocol]->scene_read.on_event(instance, event);
            }
        } else if(event.event == NfcCustomEventPollerFailure) {
            nfc_poller_stop(instance->poller);
            nfc_poller_free(instance->poller);
            if(scene_manager_has_previous_scene(instance->scene_manager, NfcSceneDetect)) {
                scene_manager_search_and_switch_to_previous_scene(
                    instance->scene_manager, NfcSceneDetect);
            } else if(scene_manager_has_previous_scene(
                          instance->scene_manager, NfcSceneKineticRead)) {
                scene_manager_search_and_switch_to_previous_scene(
                    instance->scene_manager, NfcSceneKineticRead);
            }
            consumed = true;
        } else if(event.event == NfcCustomEventCardDetected) {
            const NfcProtocol protocol =
                nfc_detected_protocols_get_selected(instance->detected_protocols);
            consumed = nfc_protocol_support[protocol]->scene_read.on_event(instance, event);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_poller_stop(instance->poller);
        nfc_poller_free(instance->poller);
        if(instance->kinetic_read &&
           scene_manager_has_previous_scene(instance->scene_manager, NfcSceneKineticRead)) {
            // Cancel goes back to the portrait reader, which scans again.
            scene_manager_search_and_switch_to_previous_scene(
                instance->scene_manager, NfcSceneKineticRead);
        } else {
            static const uint32_t possible_scenes[] = {NfcSceneSelectProtocol, NfcSceneStart};
            scene_manager_search_and_switch_to_previous_scene_one_of(
                instance->scene_manager, possible_scenes, COUNT_OF(possible_scenes));
        }
        consumed = true;
    }

    return consumed;
}

static void nfc_protocol_support_scene_read_on_exit(NfcApp* instance) {
    popup_reset(instance->popup);
    if(instance->kinetic_read) kinetic_status_reset(instance->kinetic_status);

    nfc_blink_stop(instance);
}

// SceneReadMenu
static void nfc_protocol_support_scene_read_menu_on_enter(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);

    Submenu* submenu = instance->submenu;

    submenu_add_item(
        submenu,
        "Save",
        SubmenuIndexCommonSave,
        nfc_protocol_support_common_submenu_callback,
        instance);

    if(scene_manager_has_previous_scene(instance->scene_manager, NfcSceneGenerateInfo)) {
        submenu_add_item(
            submenu,
            "Change UID",
            SubmenuIndexCommonEdit,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateUid)) {
        submenu_add_item(
            submenu,
            "Emulate UID",
            SubmenuIndexCommonEmulate,
            nfc_protocol_support_common_submenu_callback,
            instance);

    } else if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateFull)) {
        submenu_add_item(
            submenu,
            "Emulate",
            SubmenuIndexCommonEmulate,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    nfc_protocol_support[protocol]->scene_read_menu.on_enter(instance);

    submenu_add_item(
        submenu,
        "Info",
        SubmenuIndexCommonInfo,
        nfc_protocol_support_common_submenu_callback,
        instance);

    submenu_set_selected_item(
        instance->submenu,
        scene_manager_get_scene_state(instance->scene_manager, NfcSceneReadMenu));

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewMenu);
}

static bool
    nfc_protocol_support_scene_read_menu_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(instance->scene_manager, NfcSceneReadMenu, event.event);

        if(event.event == SubmenuIndexCommonSave) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneSaveName);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonInfo) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneInfo);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonEmulate) {
            dolphin_deed(DolphinDeedNfcEmulate);
            scene_manager_next_scene(instance->scene_manager, NfcSceneEmulate);
            consumed = true;
        } else {
            const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
            consumed = nfc_protocol_support[protocol]->scene_read_menu.on_event(instance, event);
        }

    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_set_scene_state(instance->scene_manager, NfcSceneSavedMenu, 0);
    }

    return consumed;
}

// Same for read_menu and saved_menu
static void nfc_protocol_support_scene_read_saved_menu_on_exit(NfcApp* instance) {
    submenu_reset(instance->submenu);
}

// SceneReadSuccess
// KineticOS portrait Card Found menu. Row 0 names the card type and opens its info (the
// parsed card view when a supported-card plugin recognised it, so no data is hidden).
// An Unlock row appears when the held card still has locked data.

static bool nfc_kinetic_card_needs_unlock(NfcDevice* device) {
    const NfcProtocol protocol = nfc_device_get_protocol(device);
    switch(protocol) {
    case NfcProtocolMfClassic:
        return !mf_classic_is_card_read(nfc_device_get_data(device, NfcProtocolMfClassic));
    case NfcProtocolMfUltralight:
        return !mf_ultralight_is_all_data_read(nfc_device_get_data(device, NfcProtocolMfUltralight));
    case NfcProtocolSlix:
        return slix_is_privacy_mode(nfc_device_get_data(device, NfcProtocolSlix));
    default:
        return false;
    }
}

typedef enum {
    NfcKineticFoundActionInfo,
    NfcKineticFoundActionEmulate,
    NfcKineticFoundActionSave,
    NfcKineticFoundActionUnlock,
    NfcKineticFoundActionMore,
    NfcKineticFoundActionRetry,
    NfcKineticFoundActionCount,
} NfcKineticFoundAction;

static struct {
    uint8_t actions[NfcKineticFoundActionCount];
    size_t count;
    bool parsed;
} nfc_kinetic_found;

static void nfc_protocol_support_kinetic_list_callback(void* context, uint32_t index) {
    NfcApp* instance = context;
    view_dispatcher_send_custom_event(instance->view_dispatcher, index);
}

static void nfc_protocol_support_kinetic_found_add(
    NfcApp* instance,
    const char* label,
    NfcKineticFoundAction action) {
    if(nfc_kinetic_found.count >= NfcKineticFoundActionCount) return;
    if(kinetic_list_add_item(instance->kinetic_list, label)) {
        nfc_kinetic_found.actions[nfc_kinetic_found.count++] = action;
    }
}

static void nfc_protocol_support_scene_read_success_kinetic_enter(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    KineticList* list = instance->kinetic_list;

    FuriString* temp_str = furi_string_alloc();
    nfc_kinetic_found.parsed =
        nfc_supported_cards_parse(instance->nfc_supported_cards, instance->nfc_device, temp_str);
    nfc_kinetic_found.count = 0;

    furi_string_set(temp_str, nfc_device_get_name(instance->nfc_device, NfcDeviceNameTypeShort));
    furi_string_replace_str(temp_str, "Mifare", "MIFARE");

    kinetic_list_reset(list);
    kinetic_list_set_title(list, "Found");
    nfc_protocol_support_kinetic_found_add(
        instance, furi_string_get_cstr(temp_str), NfcKineticFoundActionInfo);
    if(nfc_protocol_support_has_feature(
           protocol, NfcProtocolFeatureEmulateFull | NfcProtocolFeatureEmulateUid)) {
        nfc_protocol_support_kinetic_found_add(instance, "Emulate", NfcKineticFoundActionEmulate);
    }
    nfc_protocol_support_kinetic_found_add(instance, "Save", NfcKineticFoundActionSave);
    if(nfc_kinetic_card_needs_unlock(instance->nfc_device)) {
        nfc_protocol_support_kinetic_found_add(instance, "Unlock", NfcKineticFoundActionUnlock);
    }
    nfc_protocol_support_kinetic_found_add(instance, "More", NfcKineticFoundActionMore);
    nfc_protocol_support_kinetic_found_add(instance, "Retry", NfcKineticFoundActionRetry);
    furi_string_free(temp_str);

    // Scene state holds the focused row + 1; 0 focuses the first action after the name.
    const uint32_t state =
        scene_manager_get_scene_state(instance->scene_manager, NfcSceneReadSuccess);
    kinetic_list_set_selected(list, state ? state - 1 : 1);
    kinetic_list_set_callback(list, nfc_protocol_support_kinetic_list_callback, instance);

    notification_message_block(instance->notifications, &sequence_set_green_255);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewKineticList);

    if(instance->kinetic_unlock_pending) {
        // Came here from the hub's Unlock: go on to the methods without stopping,
        // unless the read already opened the card (stay on Card Found then).
        instance->kinetic_unlock_pending = false;
        if(nfc_kinetic_card_needs_unlock(instance->nfc_device)) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneKineticUnlock);
        }
    }
}

static bool nfc_protocol_support_scene_read_success_kinetic_event(
    NfcApp* instance,
    SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event < nfc_kinetic_found.count) {
        scene_manager_set_scene_state(
            instance->scene_manager, NfcSceneReadSuccess, event.event + 1);
        const uint8_t action = nfc_kinetic_found.actions[event.event];

        if(action == NfcKineticFoundActionInfo) {
            if(nfc_kinetic_found.parsed) {
                scene_manager_next_scene(instance->scene_manager, NfcSceneSupportedCard);
            } else {
                // Info's Back returns here when no Saved/Read menu is below it.
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcSceneSupportedCard, false);
                scene_manager_next_scene(instance->scene_manager, NfcSceneInfo);
            }
        } else if(action == NfcKineticFoundActionEmulate) {
            dolphin_deed(DolphinDeedNfcEmulate);
            scene_manager_next_scene(instance->scene_manager, NfcSceneEmulate);
        } else if(action == NfcKineticFoundActionSave) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneSaveName);
        } else if(action == NfcKineticFoundActionUnlock) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneKineticUnlock);
        } else if(action == NfcKineticFoundActionMore) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneReadMenu);
        } else if(scene_manager_has_previous_scene(instance->scene_manager, NfcSceneKineticRead)) {
            // Retry: scan again on the portrait reader.
            scene_manager_set_scene_state(instance->scene_manager, NfcSceneReadSuccess, 0);
            scene_manager_search_and_switch_to_previous_scene(
                instance->scene_manager, NfcSceneKineticRead);
        } else {
            scene_manager_next_scene(instance->scene_manager, NfcSceneRetryConfirm);
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_set_scene_state(instance->scene_manager, NfcSceneReadSuccess, 0);
        scene_manager_next_scene(instance->scene_manager, NfcSceneExitConfirm);
        consumed = true;
    }

    return consumed;
}

static void nfc_protocol_support_scene_read_success_on_enter(NfcApp* instance) {
    if(instance->kinetic_read) {
        nfc_protocol_support_scene_read_success_kinetic_enter(instance);
        return;
    }

    Widget* widget = instance->widget;

    FuriString* temp_str = furi_string_alloc();
    if(nfc_supported_cards_parse(instance->nfc_supported_cards, instance->nfc_device, temp_str)) {
        widget_add_text_scroll_element(
            instance->widget, 0, 0, 128, 52, furi_string_get_cstr(temp_str));
    } else {
        const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
        nfc_protocol_support[protocol]->scene_read_success.on_enter(instance);
    }

    furi_string_free(temp_str);

    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Retry", nfc_protocol_support_common_widget_callback, instance);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "More", nfc_protocol_support_common_widget_callback, instance);

    notification_message_block(instance->notifications, &sequence_set_green_255);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewWidget);
}

static bool
    nfc_protocol_support_scene_read_success_on_event(NfcApp* instance, SceneManagerEvent event) {
    if(instance->kinetic_read) {
        return nfc_protocol_support_scene_read_success_kinetic_event(instance, event);
    }

    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneRetryConfirm);
            consumed = true;

        } else if(event.event == GuiButtonTypeRight) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneReadMenu);
            consumed = true;
        }

    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_next_scene(instance->scene_manager, NfcSceneExitConfirm);
        consumed = true;
    }

    return consumed;
}

static void nfc_protocol_support_scene_read_success_on_exit(NfcApp* instance) {
    notification_message_block(instance->notifications, &sequence_reset_green);
    widget_reset(instance->widget);
    if(instance->kinetic_read) {
        kinetic_list_set_callback(instance->kinetic_list, NULL, NULL);
        kinetic_list_reset(instance->kinetic_list);
    }
}

// SceneSavedMenu
// KineticOS-only item. Protocol items start at SubmenuIndexCommonMax and stay well below it.
#define SubmenuIndexKineticIcon (50)

static void nfc_protocol_support_scene_saved_menu_on_enter(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);

    Submenu* submenu = instance->submenu;

    // Header submenu items
    if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateUid)) {
        submenu_add_item(
            submenu,
            "Emulate UID",
            SubmenuIndexCommonEmulate,
            nfc_protocol_support_common_submenu_callback,
            instance);

    } else if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateFull)) {
        submenu_add_item(
            submenu,
            "Emulate",
            SubmenuIndexCommonEmulate,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEditUid)) {
        submenu_add_item(
            submenu,
            "Edit UID",
            SubmenuIndexCommonEdit,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    // Protocol-dependent menu items
    nfc_protocol_support[protocol]->scene_saved_menu.on_enter(instance);

    // Trailer submenu items
    if(nfc_has_shadow_file(instance)) {
        submenu_add_item(
            submenu,
            "Restore to Original State",
            SubmenuIndexCommonRestore,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    if(instance->kinetic_read) {
        submenu_add_item(
            submenu,
            "Icon",
            SubmenuIndexKineticIcon,
            nfc_protocol_support_common_submenu_callback,
            instance);
    }

    submenu_add_item(
        submenu,
        "Rename",
        SubmenuIndexCommonRename,
        nfc_protocol_support_common_submenu_callback,
        instance);
    submenu_add_item(
        submenu,
        "Delete",
        SubmenuIndexCommonDelete,
        nfc_protocol_support_common_submenu_callback,
        instance);
    submenu_add_item(
        submenu,
        "Info",
        SubmenuIndexCommonInfo,
        nfc_protocol_support_common_submenu_callback,
        instance);

    submenu_set_selected_item(
        instance->submenu,
        scene_manager_get_scene_state(instance->scene_manager, NfcSceneSavedMenu));

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewMenu);
}

static bool
    nfc_protocol_support_scene_saved_menu_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(instance->scene_manager, NfcSceneSavedMenu, event.event);

        if(event.event == SubmenuIndexCommonRestore) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneRestoreOriginalConfirm);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonInfo) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneSupportedCard);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonRename) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneSaveName);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonDelete) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneDelete);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonEmulate) {
            const bool is_added =
                scene_manager_has_previous_scene(instance->scene_manager, NfcSceneSetType);
            dolphin_deed(is_added ? DolphinDeedNfcAddEmulate : DolphinDeedNfcEmulate);
            scene_manager_next_scene(instance->scene_manager, NfcSceneEmulate);
            consumed = true;
        } else if(event.event == SubmenuIndexCommonEdit) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneSetUid);
            consumed = true;
        } else if(event.event == SubmenuIndexKineticIcon) {
            scene_manager_next_scene(instance->scene_manager, NfcSceneKineticIcon);
            consumed = true;
        } else {
            const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
            consumed = nfc_protocol_support[protocol]->scene_saved_menu.on_event(instance, event);
        }

    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_set_scene_state(instance->scene_manager, NfcSceneSavedMenu, 0);
    }

    return consumed;
}

// SceneSaveName

static void nfc_protocol_support_scene_save_name_on_enter(NfcApp* instance) {
    FuriString* folder_path = furi_string_alloc();
    TextInput* text_input = instance->text_input;

    bool name_is_empty = furi_string_empty(instance->file_name);
    if(name_is_empty) {
        furi_string_set(instance->file_path, NFC_APP_FOLDER);
        name_generator_make_auto(
            instance->text_store, NFC_TEXT_STORE_SIZE, NFC_APP_FILENAME_PREFIX);
        furi_string_set(folder_path, NFC_APP_FOLDER);
    } else {
        nfc_text_store_set(instance, "%s", furi_string_get_cstr(instance->file_name));
        path_extract_dirname(furi_string_get_cstr(instance->file_path), folder_path);
    }

    text_input_set_header_text(text_input, "Name the card");
    text_input_set_result_callback(
        text_input,
        nfc_protocol_support_common_text_input_done_callback,
        instance,
        instance->text_store,
        NFC_NAME_SIZE,
        name_is_empty);

    ValidatorIsFile* validator_is_file = validator_is_file_alloc_init(
        furi_string_get_cstr(folder_path),
        NFC_APP_EXTENSION,
        furi_string_get_cstr(instance->file_name));
    text_input_set_validator(text_input, validator_is_file_callback, validator_is_file);

    furi_string_free(folder_path);

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewTextInput);
}

static bool
    nfc_protocol_support_scene_save_name_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventTextInputDone) {
            FuriString* old_name = furi_string_alloc_set(instance->file_name);
            if(!furi_string_empty(instance->file_name)) {
                nfc_delete(instance);
            }
            furi_string_set(instance->file_name, instance->text_store);

            const bool saved = nfc_save(instance);
            if(saved && !furi_string_empty(old_name) &&
               furi_string_cmp(old_name, instance->file_name) != 0) {
                // The KineticOS card icon follows the card to its new name.
                nfc_kinetic_icon_rename(
                    instance->storage,
                    furi_string_get_cstr(old_name),
                    furi_string_get_cstr(instance->file_name));
            }
            furi_string_free(old_name);

            if(saved) {
                scene_manager_next_scene(instance->scene_manager, NfcSceneSaveSuccess);
                dolphin_deed(
                    scene_manager_has_previous_scene(instance->scene_manager, NfcSceneSetType) ?
                        DolphinDeedNfcAddSave :
                        DolphinDeedNfcSave);

                const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
                consumed =
                    nfc_protocol_support[protocol]->scene_save_name.on_event(instance, event);
            } else {
                consumed = scene_manager_search_and_switch_to_previous_scene(
                    instance->scene_manager, NfcSceneStart);
            }
        }
    }

    return consumed;
}

static void nfc_protocol_support_scene_save_name_on_exit(NfcApp* instance) {
    void* validator_context = text_input_get_validator_callback_context(instance->text_input);
    text_input_set_validator(instance->text_input, NULL, NULL);
    validator_is_file_free(validator_context);

    text_input_reset(instance->text_input);
}

// SceneEmulate
/**
 * @brief Current view displayed on the emulation scene.
 *
 * The emulation scehe has two states: the default one showing information about
 * the card being emulated, and the logs which show the raw data received from the reader.
 *
 * The user has the ability to switch betweeen these two scenes, however the prompt to switch is
 * only shown after some information had appered in the log view.
 */
enum {
    NfcSceneEmulateStateWidget, /**< Widget view is displayed. */
    NfcSceneEmulateStateWidgetLog, /**< Widget view with Log button is displayed */
    NfcSceneEmulateStateTextBox, /**< TextBox view is displayed. */
};

// KineticOS portrait emulation: the user's card icon with signal arcs, no dolphin.
// Left/Right pick the icon for a saved card; the choice is written on exit.
static KineticCardIcon nfc_kinetic_emulate_saved_icon;

static void nfc_protocol_support_scene_emulate_kinetic_setup(NfcApp* instance) {
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    const bool uid_only = nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateUid);
    const bool saved = !furi_string_empty(instance->file_name);
    // Amiibo live in /ext/nfc/amiibo and step among themselves, not saved cards.
    const bool amiibo = saved && furi_string_search_str(instance->file_path, "/amiibo/") !=
                                     FURI_STRING_FAILURE;
    KineticStatus* status = instance->kinetic_status;

    FuriString* temp_str = furi_string_alloc();

    kinetic_status_reset(status);
    kinetic_status_set_title(status, amiibo ? "Amiibo" : (uid_only ? "UID" : "Emulate"));
    kinetic_status_set_chip(status, "Active", true);

    nfc_kinetic_emulate_saved_icon =
        saved ?
            nfc_kinetic_icon_load(instance->storage, furi_string_get_cstr(instance->file_name)) :
            KineticCardIconCard;
    kinetic_status_set_card_icon(status, nfc_kinetic_emulate_saved_icon);

    if(saved) {
        kinetic_status_set_text(status, furi_string_get_cstr(instance->file_name));
        furi_string_set(
            temp_str, nfc_device_get_name(instance->nfc_device, NfcDeviceNameTypeShort));
        furi_string_replace_str(temp_str, "Mifare", "MIFARE");
        kinetic_status_set_detail(status, furi_string_get_cstr(temp_str));
        // Left/Right step between saved cards; the icon comes from each card's save.
        kinetic_status_set_hint(status, amiibo ? "< > Amiibo" : "< > Card");
    } else {
        kinetic_status_set_text(status, "Unsaved");
        if(uid_only) {
            // UID split after four bytes so each line fits the 56 px column.
            size_t uid_len;
            const uint8_t* uid = nfc_device_get_uid(instance->nfc_device, &uid_len);
            for(size_t i = 0; i < uid_len; ++i) {
                furi_string_cat_printf(
                    temp_str, "%02X%s", uid[i], (i + 1 == uid_len) ? "" : (i == 3 ? "\n" : " "));
            }
        } else {
            furi_string_set(
                temp_str, nfc_device_get_name(instance->nfc_device, NfcDeviceNameTypeShort));
            furi_string_replace_str(temp_str, "Mifare", "MIFARE");
        }
        kinetic_status_set_detail(status, furi_string_get_cstr(temp_str));
    }

    kinetic_status_set_animation(status, KineticStatusAnimationSignal);
    kinetic_status_set_footer(status, NULL, &I_KineticActionCancel_12x12);
    kinetic_status_set_input_callback(status, nfc_kinetic_status_input_callback, instance);

    furi_string_free(temp_str);
}

// KineticOS emulate screen: Left/Right step through saved cards, not just the icon.
// The screen stays mounted; we stop the running listener, load the neighbouring
// /ext/nfc/*.nfc, re-run the per-protocol emulate setup (which re-allocs the
// listener for the new data), and re-render. Each card shows the icon saved with it.
// Returns false if there is nothing to step to.
static bool nfc_protocol_support_scene_emulate_kinetic_load(NfcApp* instance, FuriString* path);

static bool nfc_protocol_support_scene_emulate_kinetic_switch(
    NfcApp* instance,
    bool forward) {
    if(furi_string_empty(instance->file_name)) return false;

    // The Amiibo grid already holds the full sorted set in its store. Reuse it:
    // rescanning the folder here is capped at KINETIC_LIST_MAX_ITEMS (64) names,
    // which drops the open card out of the list and makes stepping do nothing.
    const KineticGridStore* amiibo_store = instance->kinetic_grid_store;
    const bool from_amiibo =
        amiibo_store && kinetic_grid_store_count(amiibo_store) > 0 &&
        furi_string_search_str(instance->file_path, "/amiibo/") != FURI_STRING_FAILURE;
    if(from_amiibo) {
        const size_t count = kinetic_grid_store_count(amiibo_store);
        // file_name keeps the ".nfc" extension; the store holds bare names
        FuriString* bare = furi_string_alloc_set(instance->file_name);
        const size_t ext_len = strlen(NFC_APP_EXTENSION);
        if(furi_string_end_with_str(bare, NFC_APP_EXTENSION)) {
            furi_string_left(bare, furi_string_size(bare) - ext_len);
        }
        long cur = -1;
        for(size_t i = 0; i < count; i++) {
            if(strcasecmp(kinetic_grid_store_get(amiibo_store, i), furi_string_get_cstr(bare)) ==
               0) {
                cur = (long)i;
                break;
            }
        }
        furi_string_free(bare);
        if(cur < 0 || count <= 1) return false;
        const size_t next = forward ? (size_t)((cur + 1) % (long)count) :
                                      (size_t)((cur + (long)count - 1) % (long)count);
        FuriString* path = furi_string_alloc_printf(
            "%s/%s%s",
            kinetic_grid_store_folder(amiibo_store),
            kinetic_grid_store_get(amiibo_store, next),
            NFC_APP_EXTENSION);
        nfc_protocol_support_scene_emulate_kinetic_load(instance, path);
        return true;
    }

    // Step between cards in the folder the current card was opened from.
    FuriString* names[KINETIC_LIST_MAX_ITEMS];
    size_t count = 0;
    char* fname = malloc(256);
    FileInfo info;
    File* dir = storage_file_alloc(instance->storage);
    FuriString* dir_path = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(instance->file_path), dir_path);

    if(!furi_string_empty(dir_path) && storage_dir_open(dir, furi_string_get_cstr(dir_path))) {
        while(count < KINETIC_LIST_MAX_ITEMS && storage_dir_read(dir, &info, fname, 256)) {
            if(file_info_is_dir(&info) || fname[0] == '.') continue;
            const size_t len = strlen(fname);
            const size_t ext_len = strlen(NFC_APP_EXTENSION);
            if(len <= ext_len || strcasecmp(fname + len - ext_len, NFC_APP_EXTENSION) != 0)
                continue;
            FuriString* card = furi_string_alloc_set(fname);
            furi_string_left(card, furi_string_size(card) - ext_len);
            size_t pos = count;
            while(pos > 0 &&
                  strcasecmp(furi_string_get_cstr(names[pos - 1]), furi_string_get_cstr(card)) > 0) {
                names[pos] = names[pos - 1];
                pos--;
            }
            names[pos] = card;
            count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    free(fname);

    if(count <= 1) {
        for(size_t i = 0; i < count; i++) furi_string_free(names[i]);
        furi_string_free(dir_path);
        return false;
    }

    // Find the current card, then step to its neighbour (wrapping).
    long cur = -1;
    for(size_t i = 0; i < count; i++) {
        if(strcasecmp(furi_string_get_cstr(names[i]), furi_string_get_cstr(instance->file_name)) ==
           0) {
            cur = (long)i;
            break;
        }
    }
    if(cur < 0) {
        for(size_t i = 0; i < count; i++) furi_string_free(names[i]);
        furi_string_free(dir_path);
        return false;
    }
    const size_t next = forward ? (size_t)((cur + 1) % (long)count) :
                                  (size_t)((cur + (long)count - 1) % (long)count);

    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", furi_string_get_cstr(dir_path), furi_string_get_cstr(names[next]),
        NFC_APP_EXTENSION);
    furi_string_free(dir_path);
    furi_string_free(names[next]);
    for(size_t i = 0; i < count; i++)
        if((size_t)i != next) furi_string_free(names[i]);

    nfc_protocol_support_scene_emulate_kinetic_load(instance, path);
    return true;
}

// Loads the card at path into the running emulate screen: saves the icon of the
// card being left, swaps the listener, and repaints. Takes ownership of path.
static bool nfc_protocol_support_scene_emulate_kinetic_load(NfcApp* instance, FuriString* path) {
    // Persist the icon that was showing on the card we are leaving.
    const KineticCardIcon old_icon = kinetic_status_get_card_icon(instance->kinetic_status);
    if(old_icon != nfc_kinetic_emulate_saved_icon) {
        nfc_kinetic_icon_save(
            instance->storage, furi_string_get_cstr(instance->file_name), old_icon);
    }

    // Stop first: the live listener emulates from the device data buffer that
    // nfc_load_file() is about to overwrite.
    nfc_listener_stop(instance->listener);
    nfc_listener_free(instance->listener);
    instance->listener = NULL;

    // Emulate now shows this card; stock scenes (rename/delete/save) must act on it.
    FuriString* old_path = furi_string_alloc_set(instance->file_path);
    furi_string_set(instance->file_path, path);

    bool loaded = nfc_load_file(instance, path, false);
    if(!loaded) {
        furi_string_free(path);
        // Keep the screen alive on the card we had, rather than emulating nothing.
        furi_string_set(instance->file_path, old_path);
        if(!nfc_load_file(instance, old_path, false)) {
            furi_string_free(old_path);
            return false;
        }
        furi_string_free(old_path);
        const NfcProtocol p = nfc_device_get_protocol(instance->nfc_device);
        nfc_protocol_support[p]->scene_emulate.on_enter(instance);
        return false;
    }
    furi_string_free(old_path);

    // Re-run this protocol's emulate start (allocs a fresh listener on new data)
    // and repaint the portrait screen with the new card and its saved icon.
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    nfc_protocol_support[protocol]->scene_emulate.on_enter(instance);
    nfc_protocol_support_scene_emulate_kinetic_setup(instance);
    scene_manager_set_scene_state(
        instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidget);
    {
        const bool now_amiibo =
            !furi_string_empty(instance->file_name) &&
            furi_string_search_str(instance->file_path, "/amiibo/") != FURI_STRING_FAILURE;
        kinetic_status_set_hint(
            instance->kinetic_status, now_amiibo ? "< > Amiibo" : "< > Card");
    }
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewKineticStatus);
    furi_string_free(path);
    return true;
}

static void nfc_protocol_support_scene_emulate_on_enter(NfcApp* instance) {
    Widget* widget = instance->widget;
    TextBox* text_box = instance->text_box;

    FuriString* temp_str = furi_string_alloc();
    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);

    if(instance->kinetic_read) {
        nfc_protocol_support_scene_emulate_kinetic_setup(instance);
    } else {
        widget_add_icon_element(widget, 0, 3, &I_NFC_dolphin_emulation_51x64);
    }

    if(instance->kinetic_read) {
        // Portrait screen already set up above.
    } else if(nfc_protocol_support_has_feature(protocol, NfcProtocolFeatureEmulateUid)) {
        widget_add_string_element(
            widget, 90, 26, AlignCenter, AlignCenter, FontPrimary, "Emulating UID");

        size_t uid_len;
        const uint8_t* uid = nfc_device_get_uid(instance->nfc_device, &uid_len);

        for(size_t i = 0; i < uid_len; ++i) {
            furi_string_cat_printf(temp_str, "%02X ", uid[i]);
        }

        furi_string_trim(temp_str);

    } else {
        widget_add_string_element(
            widget, 90, 26, AlignCenter, AlignCenter, FontPrimary, "Emulating");
        if(!furi_string_empty(instance->file_name)) {
            furi_string_set(temp_str, instance->file_name);
        } else {
            furi_string_printf(
                temp_str,
                "Unsaved\n%s",
                nfc_device_get_name(instance->nfc_device, NfcDeviceNameTypeFull));
            furi_string_replace_str(temp_str, "Mifare", "MIFARE");
        }
    }

    if(!instance->kinetic_read) {
        widget_add_text_box_element(
            widget, 50, 33, 78, 31, AlignCenter, AlignTop, furi_string_get_cstr(temp_str), false);
    }

    furi_string_free(temp_str);

    text_box_set_font(text_box, TextBoxFontHex);
    text_box_set_focus(text_box, TextBoxFocusEnd);
    furi_string_reset(instance->text_box_store);

    // instance->listener is allocated in the respective on_enter() handler
    nfc_protocol_support[protocol]->scene_emulate.on_enter(instance);

    scene_manager_set_scene_state(
        instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidget);

    view_dispatcher_switch_to_view(
        instance->view_dispatcher, instance->kinetic_read ? NfcViewKineticStatus : NfcViewWidget);
    nfc_blink_emulate_start(instance);
}

static bool
    nfc_protocol_support_scene_emulate_kinetic_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;
    KineticStatus* status = instance->kinetic_status;
    const uint32_t state = scene_manager_get_scene_state(instance->scene_manager, NfcSceneEmulate);

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventListenerUpdate) {
            if(furi_string_size(instance->text_box_store) && state == NfcSceneEmulateStateWidget) {
                // Reader data arrived: OK now opens the log.
                kinetic_status_set_hint(status, "OK Log");
                kinetic_status_set_footer(
                    status, &I_KineticActionNext_12x12, &I_KineticActionCancel_12x12);
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidgetLog);
            }
            text_box_set_text(instance->text_box, furi_string_get_cstr(instance->text_box_store));
            consumed = true;
        } else if(event.event == NfcCustomEventKineticOk) {
            if(state == NfcSceneEmulateStateWidgetLog) {
                view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewTextBox);
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateTextBox);
            }
            consumed = true;
        } else if(
            event.event == NfcCustomEventKineticLeft ||
            event.event == NfcCustomEventKineticRight) {
            if(!furi_string_empty(instance->file_name)) {
                // Step to the neighbouring saved card. The icon belongs to each card's
                // save, so arrows never repaint it here.
                nfc_protocol_support_scene_emulate_kinetic_switch(
                    instance, event.event == NfcCustomEventKineticRight);
            }
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        if(state == NfcSceneEmulateStateTextBox) {
            view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewKineticStatus);
            scene_manager_set_scene_state(
                instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidgetLog);
            consumed = true;
        }
    }

    return consumed;
}

static bool
    nfc_protocol_support_scene_emulate_on_event(NfcApp* instance, SceneManagerEvent event) {
    if(instance->kinetic_read) {
        return nfc_protocol_support_scene_emulate_kinetic_event(instance, event);
    }

    bool consumed = false;

    const uint32_t state = scene_manager_get_scene_state(instance->scene_manager, NfcSceneEmulate);

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventListenerUpdate) {
            // Add data button to widget if data is received for the first time
            if(furi_string_size(instance->text_box_store)) {
                widget_add_button_element(
                    instance->widget,
                    GuiButtonTypeCenter,
                    "Log",
                    nfc_protocol_support_common_widget_callback,
                    instance);
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidgetLog);
            }
            // Update TextBox data
            text_box_set_text(instance->text_box, furi_string_get_cstr(instance->text_box_store));
            consumed = true;
        } else if(event.event == GuiButtonTypeCenter) {
            if(state == NfcSceneEmulateStateWidgetLog) {
                view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewTextBox);
                scene_manager_set_scene_state(
                    instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateTextBox);
                consumed = true;
            }
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        if(state == NfcSceneEmulateStateTextBox) {
            view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewWidget);
            scene_manager_set_scene_state(
                instance->scene_manager, NfcSceneEmulate, NfcSceneEmulateStateWidgetLog);
            consumed = true;
        }
    }

    return consumed;
}

static void nfc_protocol_support_scene_emulate_stop_listener(NfcApp* instance) {
    if(!instance->listener) return;
    nfc_listener_stop(instance->listener);

    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);

    if(protocol == nfc_listener_get_protocol(instance->listener)) {
        const NfcDeviceData* data = nfc_listener_get_data(instance->listener, protocol);

        if(!nfc_device_is_equal_data(instance->nfc_device, protocol, data)) {
            nfc_device_set_data(instance->nfc_device, protocol, data);
            nfc_save_shadow_file(instance);
        }
    }

    nfc_listener_free(instance->listener);
}

static void nfc_protocol_support_scene_emulate_on_exit(NfcApp* instance) {
    nfc_protocol_support_scene_emulate_stop_listener(instance);

    if(instance->kinetic_read) {
        // Save the icon picked with Left/Right, once, after the listener has stopped.
        const KineticCardIcon icon = kinetic_status_get_card_icon(instance->kinetic_status);
        if(!furi_string_empty(instance->file_name) && icon != nfc_kinetic_emulate_saved_icon) {
            nfc_kinetic_icon_save(
                instance->storage, furi_string_get_cstr(instance->file_name), icon);
        }
        kinetic_status_reset(instance->kinetic_status);
    }

    // Clear view
    widget_reset(instance->widget);
    text_box_reset(instance->text_box);
    furi_string_reset(instance->text_box_store);

    nfc_blink_stop(instance);
}

static void nfc_protocol_support_scene_rpc_on_enter(NfcApp* instance) {
    UNUSED(instance);
}

static void nfc_protocol_support_scene_rpc_setup_ui_and_emulate(NfcApp* instance) {
    nfc_text_store_set(instance, "emulating\n%s", furi_string_get_cstr(instance->file_name));

    popup_set_header(instance->popup, "NFC", 89, 42, AlignCenter, AlignBottom);
    popup_set_text(instance->popup, instance->text_store, 89, 44, AlignCenter, AlignTop);
    popup_set_icon(instance->popup, 0, 12, &I_RFIDDolphinSend_97x61);

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewPopup);

    notification_message(instance->notifications, &sequence_display_backlight_on);
    nfc_blink_emulate_start(instance);

    const NfcProtocol protocol = nfc_device_get_protocol(instance->nfc_device);
    nfc_protocol_support[protocol]->scene_emulate.on_enter(instance);

    instance->rpc_state = NfcRpcStateEmulating;
}

static bool nfc_protocol_support_scene_rpc_on_event(NfcApp* instance, SceneManagerEvent event) {
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventRpcLoadFile) {
            bool success = false;
            if(instance->rpc_state == NfcRpcStateIdle) {
                if(nfc_load_file(instance, instance->file_path, false)) {
                    nfc_protocol_support_scene_rpc_setup_ui_and_emulate(instance);
                    success = true;
                } else {
                    rpc_system_app_set_error_code(
                        instance->rpc_ctx, RpcAppSystemErrorCodeParseFile);
                    rpc_system_app_set_error_text(instance->rpc_ctx, "Cannot load key file");
                }
            }
            rpc_system_app_confirm(instance->rpc_ctx, success);
        } else if(event.event == NfcCustomEventRpcExit) {
            rpc_system_app_confirm(instance->rpc_ctx, true);
            scene_manager_stop(instance->scene_manager);
            view_dispatcher_stop(instance->view_dispatcher);
        } else if(event.event == NfcCustomEventRpcSessionClose) {
            scene_manager_stop(instance->scene_manager);
            view_dispatcher_stop(instance->view_dispatcher);
        }
        consumed = true;
    }

    return consumed;
}

static void nfc_protocol_support_scene_rpc_on_exit(NfcApp* instance) {
    if(instance->rpc_state == NfcRpcStateEmulating) {
        nfc_protocol_support_scene_emulate_stop_listener(instance);
    }

    popup_reset(instance->popup);
    text_box_reset(instance->text_box);
    furi_string_reset(instance->text_box_store);

    nfc_blink_stop(instance);
}

static const NfcProtocolSupportCommonSceneBase
    nfc_protocol_support_scenes[NfcProtocolSupportSceneCount] = {
        [NfcProtocolSupportSceneInfo] =
            {
                .on_enter = nfc_protocol_support_scene_info_on_enter,
                .on_event = nfc_protocol_support_scene_info_on_event,
                .on_exit = nfc_protocol_support_scene_info_on_exit,
            },
        [NfcProtocolSupportSceneMoreInfo] =
            {
                .on_enter = nfc_protocol_support_scene_more_info_on_enter,
                .on_event = nfc_protocol_support_scene_more_info_on_event,
                .on_exit = nfc_protocol_support_scene_more_info_on_exit,
            },
        [NfcProtocolSupportSceneRead] =
            {
                .on_enter = nfc_protocol_support_scene_read_on_enter,
                .on_event = nfc_protocol_support_scene_read_on_event,
                .on_exit = nfc_protocol_support_scene_read_on_exit,
            },
        [NfcProtocolSupportSceneReadMenu] =
            {
                .on_enter = nfc_protocol_support_scene_read_menu_on_enter,
                .on_event = nfc_protocol_support_scene_read_menu_on_event,
                .on_exit = nfc_protocol_support_scene_read_saved_menu_on_exit,
            },
        [NfcProtocolSupportSceneReadSuccess] =
            {
                .on_enter = nfc_protocol_support_scene_read_success_on_enter,
                .on_event = nfc_protocol_support_scene_read_success_on_event,
                .on_exit = nfc_protocol_support_scene_read_success_on_exit,
            },
        [NfcProtocolSupportSceneSavedMenu] =
            {
                .on_enter = nfc_protocol_support_scene_saved_menu_on_enter,
                .on_event = nfc_protocol_support_scene_saved_menu_on_event,
                .on_exit = nfc_protocol_support_scene_read_saved_menu_on_exit,
            },
        [NfcProtocolSupportSceneSaveName] =
            {
                .on_enter = nfc_protocol_support_scene_save_name_on_enter,
                .on_event = nfc_protocol_support_scene_save_name_on_event,
                .on_exit = nfc_protocol_support_scene_save_name_on_exit,
            },
        [NfcProtocolSupportSceneEmulate] =
            {
                .on_enter = nfc_protocol_support_scene_emulate_on_enter,
                .on_event = nfc_protocol_support_scene_emulate_on_event,
                .on_exit = nfc_protocol_support_scene_emulate_on_exit,
            },
        [NfcProtocolSupportSceneRpc] =
            {
                .on_enter = nfc_protocol_support_scene_rpc_on_enter,
                .on_event = nfc_protocol_support_scene_rpc_on_event,
                .on_exit = nfc_protocol_support_scene_rpc_on_exit,
            },
};
