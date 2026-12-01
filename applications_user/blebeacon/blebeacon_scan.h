#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Read-only view of nearby advertisers: passive listening only, no
 * connections, and addresses are shown only as a short hash. */

#define BLEBEACON_SCAN_NAME_MAX 16
#define BLEBEACON_SCAN_MAX      16

typedef struct {
    char name[BLEBEACON_SCAN_NAME_MAX + 1];
    uint16_t mac_hash;
    int8_t rssi;
} BleBeaconScanEntry;

/* False on SDK 88.2: the radio stack is started in the peripheral role only
 * and the SDK exports no observer (scan) call. */
bool blebeacon_scan_supported(void);

/* Copies up to `capacity` entries, returns how many were written. */
size_t blebeacon_scan_get(BleBeaconScanEntry* entries, size_t capacity);

/* 16-bit display hash of a 6-byte address. */
uint16_t blebeacon_scan_mac_hash(const uint8_t mac[6]);
