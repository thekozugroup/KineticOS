#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <extra_beacon.h>

/* Longest advertised name that always fits the 31-byte advertising payload
 * next to the flags and the Kinetic manufacturer-data structures. */
#define BLE_SPAM_NAME_MAX 14

/* State of the firmware's extra beacon before this app touched it. */
typedef struct {
    bool had_config;
    bool was_active;
    GapExtraBeaconConfig config;
    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t data_len;
} BleSpamRadioSnapshot;

void ble_spam_radio_snapshot(BleSpamRadioSnapshot* snapshot);
void ble_spam_radio_restore(const BleSpamRadioSnapshot* snapshot);
void ble_spam_radio_stop(void);

/* Advertise `name`; when `with_payload` also send the Kinetic
 * manufacturer-data test payload carrying `counter`. Returns false if the
 * radio refused. */
bool ble_spam_radio_start(
    const char* name,
    bool with_payload,
    uint32_t counter,
    uint16_t interval_ms);

/* Replace the advertising payload of the running beacon. Call with the app's
 * model locked. Returns false if the radio refused or stopped. */
bool ble_spam_radio_update(const char* name, bool with_payload, uint32_t counter);

/* Advertise a raw advertisement packet (the full 31-byte AD structure)
 * built by ble_spam_protocol. Returns false if the radio refused. */
bool ble_spam_radio_raw(const uint8_t* packet, uint8_t len, uint16_t interval_ms);

/* Replace the running beacon's advertisement packet. Returns false if the
 * radio refused or stopped. */
bool ble_spam_radio_update_raw(const uint8_t* packet, uint8_t len);
