#include "blebeacon_radio.h"

#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_version.h>
#include <string.h>

/* Bluetooth assigned numbers for the two AD structures this app sends. */
#define AD_TYPE_FLAGS               0x01
#define AD_TYPE_COMPLETE_LOCAL_NAME 0x09
#define AD_FLAGS_LE_ONLY            0x04 /* BR/EDR not supported, not discoverable */

void blebeacon_radio_snapshot(BleBeaconRadioSnapshot* snapshot) {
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

void blebeacon_radio_stop(void) {
    if(furi_hal_bt_extra_beacon_is_active()) {
        furi_hal_bt_extra_beacon_stop();
    }
}

void blebeacon_radio_restore(const BleBeaconRadioSnapshot* snapshot) {
    furi_assert(snapshot);
    blebeacon_radio_stop();
    if(!snapshot->had_config) return;

    if(!furi_hal_bt_extra_beacon_set_config(&snapshot->config)) return;
    furi_hal_bt_extra_beacon_set_data(snapshot->data, snapshot->data_len);
    if(snapshot->was_active) {
        furi_hal_bt_extra_beacon_start();
    }
}

bool blebeacon_radio_start(const char* name, uint16_t interval_ms) {
    furi_assert(name);

    size_t name_len = strlen(name);
    const size_t name_room = EXTRA_BEACON_MAX_DATA_SIZE - 3 - 2;
    if(name_len == 0) return false;
    if(name_len > name_room) name_len = name_room;

    if(!furi_hal_bt_is_alive()) return false;
    blebeacon_radio_stop();

    GapExtraBeaconConfig config = {
        .min_adv_interval_ms = interval_ms,
        .max_adv_interval_ms = interval_ms + 50,
        .adv_channel_map = GapAdvChannelMapAll,
        .adv_power_level = GapAdvPowerLevel_0dBm,
        .address_type = GapAddressTypeRandom,
    };
    /* A fixed static random address derived from this device's own MAC: it
     * stays the same between runs and differs from the main BLE address. */
    memcpy(config.address, furi_hal_version_get_ble_mac(), sizeof(config.address));
    config.address[0] ^= 0x5A;
    config.address[EXTRA_BEACON_MAC_ADDR_SIZE - 1] |= 0xC0;

    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t len = 0;
    data[len++] = 2;
    data[len++] = AD_TYPE_FLAGS;
    data[len++] = AD_FLAGS_LE_ONLY;
    data[len++] = (uint8_t)(name_len + 1);
    data[len++] = AD_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(&data[len], name, name_len);
    len += (uint8_t)name_len;

    if(!furi_hal_bt_extra_beacon_set_config(&config)) return false;
    if(!furi_hal_bt_extra_beacon_set_data(data, len)) return false;
    return furi_hal_bt_extra_beacon_start();
}
