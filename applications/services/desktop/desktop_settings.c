#include "desktop_settings.h"
#include "desktop_settings_filename.h"

#include <saved_struct.h>
#include <storage/storage.h>

#define TAG "DesktopSettings"

#define DESKTOP_SETTINGS_VER_10 (10)
#define DESKTOP_SETTINGS_VER_11 (11)
#define DESKTOP_SETTINGS_VER_12 (12)
#define DESKTOP_SETTINGS_VER_13 (13)
#define DESKTOP_SETTINGS_VER    (14)

#define DESKTOP_SETTINGS_PATH  INT_PATH(DESKTOP_SETTINGS_FILE_NAME)
#define DESKTOP_SETTINGS_MAGIC (0x17)

// v13 is the current DesktopSettings minus the v14 lock look fields
typedef struct {
    uint32_t auto_lock_delay_ms;
    uint8_t dummy_mode;
    uint8_t display_clock;
    FavoriteApp favorite_apps[FavoriteAppNumber];
    FavoriteApp dummy_apps[DummyAppNumber];
    uint8_t lock_screen_enabled;
    uint8_t home_order[DESKTOP_HOME_ITEM_COUNT];
    uint32_t home_visible_mask;
} DesktopSettingsV13;

typedef struct {
    uint32_t auto_lock_delay_ms;
    uint8_t dummy_mode;
    uint8_t display_clock;
    FavoriteApp favorite_apps[FavoriteAppNumber];
    FavoriteApp dummy_apps[DummyAppNumber];
    uint8_t lock_screen_enabled;
} DesktopSettingsV12;

typedef struct {
    uint32_t auto_lock_delay_ms;
    uint8_t dummy_mode;
    uint8_t display_clock;
    FavoriteApp favorite_apps[FavoriteAppNumber];
    FavoriteApp dummy_apps[DummyAppNumber];
} DesktopSettingsV11;

typedef struct {
    uint8_t reserved[11];
    DesktopSettingsV11 settings;
} DesktopSettingsV10;

// Actual sizes of DesktopSettings v10..v13 and the current v14
static_assert(sizeof(DesktopSettingsV10) == 1044, "DesktopSettings v10 layout changed");
static_assert(sizeof(DesktopSettingsV11) == 1032, "DesktopSettings v11 layout changed");
static_assert(sizeof(DesktopSettingsV12) == 1032, "DesktopSettings v12 layout changed");
static_assert(sizeof(DesktopSettingsV13) == 1052, "DesktopSettings v13 layout changed");
static_assert(sizeof(DesktopSettings) == 1088, "DesktopSettings v14 layout changed");
static_assert(DesktopLockStyleNumber <= 8, "lock_style stored in a uint8_t with room to grow");
static_assert(DesktopHomeItemNumber == DESKTOP_HOME_ITEM_COUNT, "Home item count mismatch");
static_assert(DESKTOP_HOME_ITEM_COUNT <= 32, "home_visible_mask holds 32 items");

static const DesktopHomeItemInfo desktop_home_items[DESKTOP_HOME_ITEM_COUNT] = {
    [DesktopHomeItemReadNfc] = {"NFC", "NFC", "kinetic-read"},
    [DesktopHomeItemReadRfid] = {"RFID", "125 kHz RFID", "kinetic-read"},
    [DesktopHomeItemRemotes] = {"Remotes", "Infrared", "kinetic-remotes"},
    [DesktopHomeItemSecurityKey] = {"2FA Key", "U2F", "kinetic-key"},
    [DesktopHomeItemDetector] = {"Field Scan", EXT_PATH("apps/NFC/kinetic_detector.fap"), NULL},
    [DesktopHomeItemTotp] = {"2FA Codes", EXT_PATH("apps/Tools/kinetic_totp.fap"), NULL},
    [DesktopHomeItemTorch] = {"Torch", EXT_PATH("apps/Tools/kinetic_torch.fap"), NULL},
    [DesktopHomeItemTimer] = {"Timer", EXT_PATH("apps/Tools/kinetic_timer.fap"), NULL},
    [DesktopHomeItemMacros] = {"Macros", EXT_PATH("apps/USB/kinetic_macros.fap"), NULL},
    [DesktopHomeItemClock] = {"Clock", EXT_PATH("apps/Tools/kinetic_clock.fap"), NULL},
    [DesktopHomeItemQr] = {"QR Card", EXT_PATH("apps/Tools/kinetic_qr.fap"), NULL},
    [DesktopHomeItemFindMy] = {"Find My", EXT_PATH("apps/Bluetooth/findmyflipper.fap"), NULL},
    [DesktopHomeItemBeacon] = {"BLE Beacon", EXT_PATH("apps/Bluetooth/blebeacon.fap"), NULL},
    [DesktopHomeItemAdvanced] = {"Advanced", NULL, NULL},
    [DesktopHomeItemApps] = {"Apps", NULL, NULL},
    [DesktopHomeItemSignalLock] = {"Signal Lock", EXT_PATH("apps/Sub-GHz/kinetic_rf.fap"), NULL},
};

// Default order: the five most used tools fill the first screen, then the rest of
// the visible items, then hidden ones the user can turn on
static const uint8_t desktop_home_default_order[DESKTOP_HOME_ITEM_COUNT] = {
    DesktopHomeItemReadNfc,
    DesktopHomeItemReadRfid,
    DesktopHomeItemSignalLock,
    DesktopHomeItemRemotes,
    DesktopHomeItemTorch,
    DesktopHomeItemTimer,
    DesktopHomeItemDetector,
    DesktopHomeItemSecurityKey,
    DesktopHomeItemAdvanced,
    DesktopHomeItemApps,
    DesktopHomeItemTotp,
    DesktopHomeItemMacros,
    DesktopHomeItemClock,
    DesktopHomeItemQr,
    DesktopHomeItemFindMy,
    DesktopHomeItemBeacon,
};

#define DESKTOP_HOME_DEFAULT_VISIBLE_MASK                                                        \
    (DESKTOP_HOME_ITEM_BIT(DesktopHomeItemReadNfc) |                                             \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemReadRfid) |                                            \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemRemotes) |                                             \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemSecurityKey) |                                         \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemDetector) |                                            \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemSignalLock) |                                          \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemTorch) | DESKTOP_HOME_ITEM_BIT(DesktopHomeItemTimer) | \
     DESKTOP_HOME_ITEM_BIT(DesktopHomeItemAdvanced) | DESKTOP_HOME_ITEM_BIT(DesktopHomeItemApps))

const DesktopHomeItemInfo* desktop_settings_home_item(uint32_t id) {
    if(id >= DESKTOP_HOME_ITEM_COUNT) return NULL;
    return &desktop_home_items[id];
}

void desktop_settings_reset_home(DesktopSettings* settings) {
    furi_assert(settings);
    memcpy(settings->home_order, desktop_home_default_order, sizeof(settings->home_order));
    settings->home_visible_mask = DESKTOP_HOME_DEFAULT_VISIBLE_MASK;
}

void desktop_settings_reset_lock(DesktopSettings* settings) {
    furi_assert(settings);
    settings->lock_style = DesktopLockStyleClock;
    settings->lock_message[0] = '\0';
}

void desktop_settings_sanitize_home(DesktopSettings* settings) {
    furi_assert(settings);

    // Keep the first valid occurrence of each id, then append the missing ones
    bool seen[DESKTOP_HOME_ITEM_COUNT] = {false};
    uint8_t order[DESKTOP_HOME_ITEM_COUNT];
    size_t count = 0;
    for(size_t i = 0; i < DESKTOP_HOME_ITEM_COUNT; i++) {
        const uint8_t id = settings->home_order[i];
        if(id < DESKTOP_HOME_ITEM_COUNT && !seen[id]) {
            seen[id] = true;
            order[count++] = id;
        }
    }
    uint32_t added_visible_mask = 0;
    for(size_t i = 0; i < DESKTOP_HOME_ITEM_COUNT; i++) {
        const uint8_t id = desktop_home_default_order[i];
        if(!seen[id]) {
            seen[id] = true;
            order[count++] = id;
            // Items introduced by a newer firmware appear by default; anything the
            // user already had stays exactly as they left it, including hidden.
            added_visible_mask |= DESKTOP_HOME_ITEM_BIT(id);
        }
    }
    furi_check(count == DESKTOP_HOME_ITEM_COUNT);
    memcpy(settings->home_order, order, sizeof(settings->home_order));

    settings->home_visible_mask &= DESKTOP_HOME_ITEM_ALL_MASK;
    settings->home_visible_mask |= (added_visible_mask & DESKTOP_HOME_ITEM_ALL_MASK);
    if(settings->home_visible_mask == 0) {
        settings->home_visible_mask = DESKTOP_HOME_ITEM_BIT(DesktopHomeItemAdvanced);
    }
}

static void desktop_settings_sanitize_lock(DesktopSettings* settings) {
    if(settings->lock_style >= DesktopLockStyleNumber) {
        settings->lock_style = DesktopLockStyleClock;
    }
    settings->lock_message[DESKTOP_LOCK_MESSAGE_MAX - 1] = '\0';
}

static void
    desktop_settings_migrate_v13(DesktopSettings* settings, const DesktopSettingsV13* old) {
    memcpy(settings, old, sizeof(DesktopSettingsV13));
    settings->lock_style = DesktopLockStyleClock;
    settings->lock_message[0] = '\0';
}

static void
    desktop_settings_migrate_v11(DesktopSettings* settings, const DesktopSettingsV11* old) {
    memset(settings, 0, sizeof(DesktopSettings));
    settings->auto_lock_delay_ms = old->auto_lock_delay_ms;
    settings->dummy_mode = old->dummy_mode;
    settings->display_clock = old->display_clock;
    memcpy(settings->favorite_apps, old->favorite_apps, sizeof(settings->favorite_apps));
    memcpy(settings->dummy_apps, old->dummy_apps, sizeof(settings->dummy_apps));
    settings->lock_screen_enabled = true;
    desktop_settings_reset_home(settings);
}

static void
    desktop_settings_migrate_v12(DesktopSettings* settings, const DesktopSettingsV12* old) {
    memset(settings, 0, sizeof(DesktopSettings));
    settings->auto_lock_delay_ms = old->auto_lock_delay_ms;
    settings->dummy_mode = old->dummy_mode;
    settings->display_clock = old->display_clock;
    memcpy(settings->favorite_apps, old->favorite_apps, sizeof(settings->favorite_apps));
    memcpy(settings->dummy_apps, old->dummy_apps, sizeof(settings->dummy_apps));
    settings->lock_screen_enabled = old->lock_screen_enabled;
    desktop_settings_reset_home(settings);
}

void desktop_settings_load(DesktopSettings* settings) {
    furi_assert(settings);

    bool success = false;

    do {
        uint8_t version;
        if(!saved_struct_get_metadata(DESKTOP_SETTINGS_PATH, NULL, &version, NULL)) break;

        if(version == DESKTOP_SETTINGS_VER) {
            success = saved_struct_load(
                DESKTOP_SETTINGS_PATH,
                settings,
                sizeof(DesktopSettings),
                DESKTOP_SETTINGS_MAGIC,
                DESKTOP_SETTINGS_VER);

            if(success) {
                desktop_settings_sanitize_home(settings);
                desktop_settings_sanitize_lock(settings);
            }

        } else if(version == DESKTOP_SETTINGS_VER_13) {
            DesktopSettingsV13* settings_v13 = malloc(sizeof(DesktopSettingsV13));

            success = saved_struct_load(
                DESKTOP_SETTINGS_PATH,
                settings_v13,
                sizeof(DesktopSettingsV13),
                DESKTOP_SETTINGS_MAGIC,
                DESKTOP_SETTINGS_VER_13);

            if(success) {
                desktop_settings_migrate_v13(settings, settings_v13);
                desktop_settings_sanitize_home(settings);
                desktop_settings_sanitize_lock(settings);
            }

            free(settings_v13);

        } else if(version == DESKTOP_SETTINGS_VER_12) {
            DesktopSettingsV12* settings_v12 = malloc(sizeof(DesktopSettingsV12));

            success = saved_struct_load(
                DESKTOP_SETTINGS_PATH,
                settings_v12,
                sizeof(DesktopSettingsV12),
                DESKTOP_SETTINGS_MAGIC,
                DESKTOP_SETTINGS_VER_12);

            if(success) {
                desktop_settings_migrate_v12(settings, settings_v12);
            }

            free(settings_v12);

        } else if(version == DESKTOP_SETTINGS_VER_11) {
            DesktopSettingsV11* settings_v11 = malloc(sizeof(DesktopSettingsV11));

            success = saved_struct_load(
                DESKTOP_SETTINGS_PATH,
                settings_v11,
                sizeof(DesktopSettingsV11),
                DESKTOP_SETTINGS_MAGIC,
                DESKTOP_SETTINGS_VER_11);

            if(success) {
                desktop_settings_migrate_v11(settings, settings_v11);
            }

            free(settings_v11);

        } else if(version == DESKTOP_SETTINGS_VER_10) {
            DesktopSettingsV10* settings_v10 = malloc(sizeof(DesktopSettingsV10));

            success = saved_struct_load(
                DESKTOP_SETTINGS_PATH,
                settings_v10,
                sizeof(DesktopSettingsV10),
                DESKTOP_SETTINGS_MAGIC,
                DESKTOP_SETTINGS_VER_10);

            if(success) {
                desktop_settings_migrate_v11(settings, &settings_v10->settings);
            }

            free(settings_v10);
        }

    } while(false);

    if(!success) {
        FURI_LOG_W(TAG, "Failed to load file, using defaults");
        memset(settings, 0, sizeof(DesktopSettings));
        settings->lock_screen_enabled = true;
        desktop_settings_reset_home(settings);
        desktop_settings_save(settings);
    }
}

void desktop_settings_save(const DesktopSettings* settings) {
    furi_assert(settings);

    const bool success = saved_struct_save(
        DESKTOP_SETTINGS_PATH,
        settings,
        sizeof(DesktopSettings),
        DESKTOP_SETTINGS_MAGIC,
        DESKTOP_SETTINGS_VER);

    if(!success) {
        FURI_LOG_E(TAG, "Failed to save file");
    }
}
