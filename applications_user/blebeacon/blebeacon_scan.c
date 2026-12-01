#include "blebeacon_scan.h"

bool blebeacon_scan_supported(void) {
    return false;
}

size_t blebeacon_scan_get(BleBeaconScanEntry* entries, size_t capacity) {
    (void)entries;
    (void)capacity;
    return 0;
}

uint16_t blebeacon_scan_mac_hash(const uint8_t mac[6]) {
    /* FNV-1a, folded to 16 bits. */
    uint32_t hash = 2166136261u;
    for(size_t i = 0; i < 6; i++) {
        hash ^= mac[i];
        hash *= 16777619u;
    }
    return (uint16_t)((hash >> 16) ^ (hash & 0xFFFF));
}
