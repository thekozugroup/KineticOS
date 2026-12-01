#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <extra_beacon.h>

/* State of the firmware's extra beacon before this app touched it. */
typedef struct {
    bool had_config;
    bool was_active;
    GapExtraBeaconConfig config;
    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t data_len;
} BleBeaconRadioSnapshot;

void blebeacon_radio_snapshot(BleBeaconRadioSnapshot* snapshot);
void blebeacon_radio_restore(const BleBeaconRadioSnapshot* snapshot);

/* Advertise `name` as a non-connectable beacon. Returns false if the radio refused. */
bool blebeacon_radio_start(const char* name, uint16_t interval_ms);
void blebeacon_radio_stop(void);
