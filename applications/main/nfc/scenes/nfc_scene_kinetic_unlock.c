#include "../nfc_app_i.h"

#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/slix/slix.h>

// Portrait Unlock menu for the KineticOS NFC app. Opened from the hub and from the
// Card Found screen when the held/loaded card still has locked data. Every method
// routes into the stock portrait attack scenes (dictionary + nested, reader capture,
// Ultralight password recovery, SLEIC/PIC unlock), so the attack code stays shared
// with the stock flows and the Kinetic kit styles the progress screens.

typedef enum {
    NfcKineticUnlockActionDict,
    NfcKineticUnlockActionReader,
    NfcKineticUnlockActionUltralight,
    NfcKineticUnlockActionUltralightCDict,
    NfcKineticUnlockActionSlix,
    NfcKineticUnlockActionNotSupported,
    NfcKineticUnlockActionCount,
} NfcKineticUnlockAction;

typedef struct {
    uint8_t actions[NfcKineticUnlockActionCount];
    size_t count;
} NfcKineticUnlockModel;

static NfcKineticUnlockModel nfc_kinetic_unlock;

// Common factory / transit default keys, tried before the long dictionary pass.
// Written once to the user dictionary the stock attack reads first.
static const char* const nfc_kinetic_unlock_default_keys[] = {
    "FFFFFFFFFFFF",
    "A0A0A1A2A3A4",
    "D3F7D3F7D3F7",
    "000000000000",
    "B0B1B2B3B4B5",
    "4D3A99C351DD",
    "1A2B3C4D5E6F",
    "FF07A0C5ABDC",
    "000000010203",
    "040202020202",
    "0A0A0A0A0A0A",
    "103050304070",
    "122C2434C1A8",
    "207A27272829",
    "B371D3B1B4C3",
    "A23AC5B13133",
    "33F20300060A",
    "E8C8055DE4CE",
    "A83202024828",
    "98C9CDC31B87",
    "082709120715",
    "08270AC196C2",
    "1CB8C8922803",
    "1FCFC6C29543",
    "2312134F4E63",
    "2A1D79633508",
    "2D1256420C6D",
    "2E5382216A28",
    "37FA37FCCCFA",
    "518461248506",
    "60C08487BF53",
    "714BD223987E",
    "80B171A273F2",
    "821AA804BCE5",
    "84AF75356C66",
    "86E6F7F7F046",
    "8FA265A72C02",
    "92C5DAE3B3E0",
    "989217133345",
    "A293AC6AC4B0",
    "AE547FB54C85",
    "AF291C24D213",
    "B01297811728",
    "BB064742C086",
    "C323617F2963",
    "CE0E2565822B",
    "D05089437B4B",
    "DF1AC304A7FE",
    "EB3D74380475",
    "EE07079F1107",
    "F4B9393C70D3",
    "F0297D6340A4",
    "F0A93C8CCB04",
    "F639493DA2D0",
    "F93A9260B27C",
    "FA6759710860",
    "FC47E5C858B2",
    "FE2692F6258F",
    "FF0CC3F65737",
    "FF3367819611",
    "FFFFF0A87A28",
};

static void nfc_kinetic_unlock_seed_user_dict(NfcApp* nfc) {
    // The stock attack tries the user dictionary first. Seed it with the common
    // factory keys the first time it is missing, so a Quick Crack on an untouched
    // card finishes in seconds instead of the full system-dictionary pass.
    if(keys_dict_check_presence(NFC_APP_MF_CLASSIC_DICT_USER_PATH)) return;

    storage_simply_mkdir(nfc->storage, EXT_PATH("nfc/assets"));

    KeysDict* dict = keys_dict_alloc(
        NFC_APP_MF_CLASSIC_DICT_USER_PATH, KeysDictModeOpenAlways, sizeof(MfClassicKey));
    if(keys_dict_get_total_keys(dict) == 0) {
        for(size_t i = 0;
            i < COUNT_OF(nfc_kinetic_unlock_default_keys) && keys_dict_get_total_keys(dict) < 200;
            i++) {
            MfClassicKey key = {};
            for(size_t b = 0; b < sizeof(MfClassicKey); b++) {
                const char* hex = nfc_kinetic_unlock_default_keys[i];
                char hi = hex[b * 2];
                char lo = hex[b * 2 + 1];
                uint8_t h = (hi <= '9') ? (hi - '0') : ((hi | 0x20) - 'a' + 10);
                uint8_t l = (lo <= '9') ? (lo - '0') : ((lo | 0x20) - 'a' + 10);
                key.data[b] = (h << 4) | l;
            }
            keys_dict_add_key(dict, key.data, sizeof(MfClassicKey));
        }
    }
    keys_dict_free(dict);
}

static void nfc_kinetic_unlock_callback(void* context, uint32_t index) {
    NfcApp* nfc = context;
    view_dispatcher_send_custom_event(nfc->view_dispatcher, index);
}

static void nfc_kinetic_unlock_add_item(NfcApp* nfc, const char* label, NfcKineticUnlockAction a) {
    if(nfc_kinetic_unlock.count >= NfcKineticUnlockActionCount) return;
    if(kinetic_list_add_item(nfc->kinetic_list, label)) {
        nfc_kinetic_unlock.actions[nfc_kinetic_unlock.count++] = a;
    }
}

void nfc_scene_kinetic_unlock_on_enter(void* context) {
    NfcApp* nfc = context;
    const NfcProtocol protocol = nfc_device_get_protocol(nfc->nfc_device);

    nfc_kinetic_unlock.count = 0;
    kinetic_list_reset(nfc->kinetic_list);
    kinetic_list_set_title(nfc->kinetic_list, "Unlock");
    kinetic_list_set_empty_text(nfc->kinetic_list, "Nothing to unlock", "Hold a locked card\nfirst");

    if(protocol == NfcProtocolMfClassic) {
        const MfClassicData* data = nfc_device_get_data(nfc->nfc_device, NfcProtocolMfClassic);
        if(!mf_classic_is_card_read(data)) {
            nfc_kinetic_unlock_seed_user_dict(nfc);
            nfc_kinetic_unlock_add_item(nfc, "Try All Keys", NfcKineticUnlockActionDict);
            nfc_kinetic_unlock_add_item(nfc, "Wait For Reader", NfcKineticUnlockActionReader);
        }
    } else if(protocol == NfcProtocolMfUltralight) {
        const MfUltralightData* data =
            nfc_device_get_data(nfc->nfc_device, NfcProtocolMfUltralight);
        if(!mf_ultralight_is_all_data_read(data)) {
            if(data->type == MfUltralightTypeMfulC) {
                nfc_kinetic_unlock_add_item(
                    nfc, "Guess Password", NfcKineticUnlockActionUltralightCDict);
            } else {
                nfc_kinetic_unlock_add_item(nfc, "Unlock", NfcKineticUnlockActionUltralight);
            }
        }
    } else if(protocol == NfcProtocolSlix) {
        nfc_kinetic_unlock_add_item(nfc, "Unlock", NfcKineticUnlockActionSlix);
    }

    if(nfc_kinetic_unlock.count == 0 && protocol != NfcProtocolInvalid) {
        nfc_kinetic_unlock_add_item(nfc, "Open Card", NfcKineticUnlockActionNotSupported);
    }

    kinetic_list_set_callback(nfc->kinetic_list, nfc_kinetic_unlock_callback, nfc);
    kinetic_list_set_selected(nfc->kinetic_list, 0);

    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticList);
}

bool nfc_scene_kinetic_unlock_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event < nfc_kinetic_unlock.count) {
        switch(nfc_kinetic_unlock.actions[event.event]) {
        case NfcKineticUnlockActionDict:
            scene_manager_next_scene(nfc->scene_manager, NfcSceneMfClassicDictAttack);
            consumed = true;
            break;
        case NfcKineticUnlockActionReader:
            scene_manager_set_scene_state(
                nfc->scene_manager, NfcSceneSaveConfirm, NfcSceneSaveConfirmStateDetectReader);
            scene_manager_next_scene(nfc->scene_manager, NfcSceneSaveConfirm);
            consumed = true;
            break;
        case NfcKineticUnlockActionUltralight:
            scene_manager_next_scene(nfc->scene_manager, NfcSceneMfUltralightUnlockMenu);
            consumed = true;
            break;
        case NfcKineticUnlockActionUltralightCDict:
            scene_manager_next_scene(nfc->scene_manager, NfcSceneMfUltralightCDictAttack);
            consumed = true;
            break;
        case NfcKineticUnlockActionSlix:
            scene_manager_next_scene(nfc->scene_manager, NfcSceneSlixUnlockMenu);
            consumed = true;
            break;
        case NfcKineticUnlockActionNotSupported:
            nfc_kinetic_show_result(nfc, "Locked", "This card type\ncan't be opened\nfrom the device");
            consumed = true;
            break;
        case NfcKineticUnlockActionCount:
            break;
        }
    } else if(event.type == SceneManagerEventTypeCustom && event.event == NfcCustomEventViewExit) {
        // The "Locked" result card's timeout closes it.
        consumed = scene_manager_previous_scene(nfc->scene_manager);
    } else if(event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_previous_scene(nfc->scene_manager);
    }

    return consumed;
}

void nfc_scene_kinetic_unlock_on_exit(void* context) {
    NfcApp* nfc = context;
    kinetic_list_set_callback(nfc->kinetic_list, NULL, NULL);
    kinetic_list_reset(nfc->kinetic_list);
    nfc_kinetic_unlock.count = 0;
}
