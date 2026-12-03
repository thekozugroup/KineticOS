#include <furi_hal_region.h>
#include <furi_hal_version.h>
#include <furi_hal_rtc.h>
#include <furi.h>

const FuriHalRegion furi_hal_region_zero = {
    .country_code = "00",
    .bands_count = 1,
    .bands = {
        {
            .start = 0,
            .end = 1000000000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
    }};

const FuriHalRegion furi_hal_region_eu_ru = {
    .country_code = "EU",
    .bands_count = 2,
    .bands = {
        {
            .start = 433050000,
            .end = 434790000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
        {
            .start = 868150000,
            .end = 868550000,
            .power_limit = 12,
            .duty_cycle = 50,
        }}};

const FuriHalRegion furi_hal_region_us_ca_au = {
    .country_code = "US",
    .bands_count = 3,
    .bands = {
        {
            .start = 304100000,
            .end = 321950000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
        {
            .start = 433050000,
            .end = 434790000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
        {
            .start = 915000000,
            .end = 928000000,
            .power_limit = 12,
            .duty_cycle = 50,
        }}};

const FuriHalRegion furi_hal_region_jp = {
    .country_code = "JP",
    .bands_count = 2,
    .bands = {
        {
            .start = 312000000,
            .end = 315250000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
        {
            .start = 920500000,
            .end = 923500000,
            .power_limit = 12,
            .duty_cycle = 50,
        }}};

static const FuriHalRegion* const furi_hal_static_regions[] = {
    [FuriHalVersionRegionUnknown] = &furi_hal_region_zero,
    [FuriHalVersionRegionEuRu] = &furi_hal_region_eu_ru,
    [FuriHalVersionRegionUsCaAu] = &furi_hal_region_us_ca_au,
    [FuriHalVersionRegionJp] = &furi_hal_region_jp,
};

static FuriHalRegion* furi_hal_dynamic_region;
static FuriMutex* furi_hal_dynamic_region_mutex;

/* KineticOS: opt-in removal of the transmit region gate. The setting lives in
 * the two unused bits of the RTC system register (SystemReg.log_reserved) so it
 * survives reboot but not a factory reset (furi_hal_rtc_reset_registers clears
 * them back to the KineticOS default). No stock code reads or writes those two
 * bits; every other setter edits this register through the SystemReg struct,
 * which leaves them untouched. The operator is responsible for local radio
 * regulations when it is unlocked. */
#define FURI_HAL_REGION_UNSET_FIRMWARE_BIT (1 << 5)
#define FURI_HAL_REGION_KINETICOS_TX_BIT   (1 << 4)
#define FURI_HAL_REGION_UNSET_MASK \
    (FURI_HAL_REGION_UNSET_FIRMWARE_BIT | FURI_HAL_REGION_KINETICOS_TX_BIT)

/* One wide band covers every frequency callers ask about (24 MHz .. CC1101 max).
 * Band fields are uint32_t, so this is the ceiling the radio chip itself supports.
 * Power and duty-cycle limits still come from the chip's own TX path rules. */
static const FuriHalRegion furi_hal_region_worldwide = {
    .country_code = "WW",
    .bands_count = 1,
    .bands = {
        {
            .start = 24000000,
            .end = 3480000000,
            .power_limit = 12,
            .duty_cycle = 50,
        },
    }};

static bool furi_hal_region_tx_unlocked(void) {
    const uint32_t system = furi_hal_rtc_get_register(FuriHalRtcRegisterSystem);
    if((system & FURI_HAL_REGION_UNSET_FIRMWARE_BIT) == 0) {
        /* Fresh hardware or factory reset: default to unlocked on KineticOS
         * and stamp the marker so a later manual opt-out sticks. */
        furi_hal_rtc_set_register(
            FuriHalRtcRegisterSystem, system | FURI_HAL_REGION_UNSET_FIRMWARE_BIT);
        return true;
    }
    return (system & FURI_HAL_REGION_KINETICOS_TX_BIT) != 0;
}

bool furi_hal_region_tx_unlock_enabled(void) {
    return furi_hal_region_tx_unlocked();
}

void furi_hal_region_tx_unlock_set(bool enabled) {
    const uint32_t system = furi_hal_rtc_get_register(FuriHalRtcRegisterSystem);
    uint32_t next = (system & ~FURI_HAL_REGION_UNSET_MASK) | FURI_HAL_REGION_UNSET_FIRMWARE_BIT;
    if(enabled) {
        next |= FURI_HAL_REGION_KINETICOS_TX_BIT;
    }
    furi_hal_rtc_set_register(FuriHalRtcRegisterSystem, next);
}

void furi_hal_region_init(void) {
    furi_assert(furi_hal_dynamic_region_mutex == NULL);
    furi_hal_dynamic_region_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
}

const FuriHalRegion* furi_hal_region_get(void) {
    const FuriHalVersionRegion region = furi_hal_version_get_hw_region();
    const FuriHalRegion* ret;

    if(furi_hal_region_tx_unlocked()) {
        /* KineticOS: the TX gate is open, every frequency is one wide band. */
        return &furi_hal_region_worldwide;
    }

    furi_check(furi_mutex_acquire(furi_hal_dynamic_region_mutex, FuriWaitForever) == FuriStatusOk);

    if(region < FuriHalVersionRegionWorld && furi_hal_dynamic_region == NULL) {
        ret = furi_hal_static_regions[region];
    } else {
        ret = furi_hal_dynamic_region;
    }

    furi_check(furi_mutex_release(furi_hal_dynamic_region_mutex) == FuriStatusOk);

    return ret;
}

void furi_hal_region_set(FuriHalRegion* region) {
    furi_check(region);

    furi_check(furi_mutex_acquire(furi_hal_dynamic_region_mutex, FuriWaitForever) == FuriStatusOk);

    if(furi_hal_dynamic_region) {
        free(furi_hal_dynamic_region);
    }

    furi_hal_dynamic_region = region;

    furi_check(furi_mutex_release(furi_hal_dynamic_region_mutex) == FuriStatusOk);
}

bool furi_hal_region_is_provisioned(void) {
    return furi_hal_region_get() != NULL;
}

const char* furi_hal_region_get_name(void) {
    const FuriHalRegion* region = furi_hal_region_get();

    if(region) {
        return region->country_code;
    } else {
        return "--";
    }
}

bool furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    return furi_hal_region_get_band(frequency) != NULL;
}

const FuriHalRegionBand* furi_hal_region_get_band(uint32_t frequency) {
    const FuriHalRegion* region = furi_hal_region_get();

    if(!region) {
        return NULL;
    }

    for(size_t i = 0; i < region->bands_count; i++) {
        if(region->bands[i].start <= frequency && region->bands[i].end >= frequency) {
            return &region->bands[i];
        }
    }

    return NULL;
}
