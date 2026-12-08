#include "ble_spam_radio.h"

#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_version.h>
#include <string.h>

/* Bluetooth assigned numbers for the AD structures this app sends. */
#define AD_TYPE_FLAGS               0x01
#define AD_TYPE_COMPLETE_LOCAL_NAME 0x09
#define AD_TYPE_MANUFACTURER_DATA   0xFF
#define AD_FLAGS_LE_ONLY            0x04 /* BR/EDR not supported, not discoverable */

/* Kinetic's own test beacon marker. Company id 0x0AB0 is unassigned test
 * space; the payload spells "KNT" and carries a byte counter. It deliberately
 * copies no real vendor format. */
#define KINETIC_COMPANY_ID_LO 0xB0
#define KINETIC_COMPANY_ID_HI 0x0A
#define KINETIC_PAYLOAD_TAG   'K'

static uint8_t ble_spam_build_payload(
    uint8_t* out,
    size_t out_size,
    const char* name,
    bool with_payload,
    uint32_t counter) {
    uint8_t len = 0;
    size_t name_len = strlen(name);
    if(name_len > BLE_SPAM_NAME_MAX) name_len = BLE_SPAM_NAME_MAX;

    /* Flags, always first. */
    if(out_size < (size_t)(len + 3)) return 0;
    out[len++] = 2;
    out[len++] = AD_TYPE_FLAGS;
    out[len++] = AD_FLAGS_LE_ONLY;

    /* Complete local name. */
    if(out_size < (size_t)(len + 2 + name_len)) return 0;
    out[len++] = (uint8_t)(name_len + 1);
    out[len++] = AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(&out[len], name, name_len);
    len += (uint8_t)name_len;

    /* Kinetic manufacturer-data test payload. */
    if(with_payload) {
        const uint8_t payload_len = 4 + 4; /* tag + company id + counter */
        if(out_size < (size_t)(len + 2 + payload_len)) return 0;
        out[len++] = payload_len;
        out[len++] = AD_TYPE_MANUFACTURER_DATA;
        out[len++] = KINETIC_COMPANY_ID_LO;
        out[len++] = KINETIC_COMPANY_ID_HI;
        out[len++] = KINETIC_PAYLOAD_TAG;
        out[len++] = (uint8_t)counter;
    }
    return len;
}

static bool ble_spam_build_config(GapExtraBeaconConfig* config, uint16_t interval_ms) {
    memset(config, 0, sizeof(*config));
    config->min_adv_interval_ms = interval_ms;
    config->max_adv_interval_ms = interval_ms + 50;
    config->adv_channel_map = GapAdvChannelMapAll;
    config->adv_power_level = GapAdvPowerLevel_0dBm;
    config->address_type = GapAddressTypeRandom;
    /* A fixed static random address derived from this device's own MAC: it
     * stays the same between runs and differs from the main BLE address. */
    memcpy(config->address, furi_hal_version_get_ble_mac(), sizeof(config->address));
    config->address[0] ^= 0xA5;
    config->address[EXTRA_BEACON_MAC_ADDR_SIZE - 1] |= 0xC0;
    return true;
}

void ble_spam_radio_snapshot(BleSpamRadioSnapshot* snapshot) {
    furi_assert(snapshot);
    memset(snapshot, 0, sizeof(*snapshot));

    const GapExtraBeaconConfig* config = furi_hal_bt_extra_beacon_get_config();
    if(config) {
        snapshot->had_config = true;
        snapshot->config = *config;
        snapshot->data_len = furi_hal_bt_extra_beacon_get_data(snapshot->data);
        if(snapshot->data_len > EXTRA_BEACON_MAX_DATA_SIZE) snapshot->data_len = 0;
    }
    snapshot->was_active = furi_hal_bt_extra_beacon_is_active();
}

void ble_spam_radio_stop(void) {
    if(furi_hal_bt_extra_beacon_is_active()) {
        furi_hal_bt_extra_beacon_stop();
    }
}

void ble_spam_radio_restore(const BleSpamRadioSnapshot* snapshot) {
    furi_assert(snapshot);
    ble_spam_radio_stop();
    if(!snapshot->had_config) return;

    if(!furi_hal_bt_extra_beacon_set_config(&snapshot->config)) return;
    furi_hal_bt_extra_beacon_set_data(snapshot->data, snapshot->data_len);
    if(snapshot->was_active) {
        furi_hal_bt_extra_beacon_start();
    }
}

bool ble_spam_radio_start(
    const char* name,
    bool with_payload,
    uint32_t counter,
    uint16_t interval_ms) {
    furi_assert(name);
    if(strlen(name) == 0) return false;
    if(!furi_hal_bt_is_alive()) return false;
    ble_spam_radio_stop();

    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t len = ble_spam_build_payload(data, sizeof(data), name, with_payload, counter);
    if(len == 0) return false;

    GapExtraBeaconConfig config;
    if(!ble_spam_build_config(&config, interval_ms)) return false;
    if(!furi_hal_bt_extra_beacon_set_config(&config)) return false;
    if(!furi_hal_bt_extra_beacon_set_data(data, len)) return false;
    return furi_hal_bt_extra_beacon_start();
}

bool ble_spam_radio_update(const char* name, bool with_payload, uint32_t counter) {
    furi_assert(name);
    if(!furi_hal_bt_extra_beacon_is_active()) return false;

    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t len = ble_spam_build_payload(data, sizeof(data), name, with_payload, counter);
    if(len == 0) return false;
    return furi_hal_bt_extra_beacon_set_data(data, len);
}

bool ble_spam_radio_raw(const uint8_t* packet, uint8_t len, uint16_t interval_ms) {
    furi_assert(packet);
    if(len == 0 || len > EXTRA_BEACON_MAX_DATA_SIZE) return false;
    if(!furi_hal_bt_is_alive()) return false;
    ble_spam_radio_stop();

    GapExtraBeaconConfig config;
    if(!ble_spam_build_config(&config, interval_ms)) return false;
    if(!furi_hal_bt_extra_beacon_set_config(&config)) return false;
    if(!furi_hal_bt_extra_beacon_set_data(packet, len)) return false;
    return furi_hal_bt_extra_beacon_start();
}

bool ble_spam_radio_update_raw(const uint8_t* packet, uint8_t len) {
    furi_assert(packet);
    if(!furi_hal_bt_extra_beacon_is_active()) return false;
    if(len == 0 || len > EXTRA_BEACON_MAX_DATA_SIZE) return false;
    return furi_hal_bt_extra_beacon_set_data(packet, len);
}
