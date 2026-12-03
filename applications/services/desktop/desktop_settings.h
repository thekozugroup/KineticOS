#pragma once

#include <stdint.h>

typedef enum {
    FavoriteAppLeftShort,
    FavoriteAppLeftLong,
    FavoriteAppRightShort,
    FavoriteAppRightLong,
    FavoriteAppNumber,
} FavoriteAppShortcut;

typedef enum {
    DummyAppLeft,
    DummyAppRight,
    DummyAppDown,
    DummyAppOk,
    DummyAppNumber,
} DummyAppShortcut;

/** Items the KineticOS portrait home screen can show.
 *
 * The values are stored in DesktopSettings::home_order, so append new items
 * at the end and never renumber existing ones.
 */
typedef enum {
    DesktopHomeItemReadNfc,
    DesktopHomeItemReadRfid,
    DesktopHomeItemRemotes,
    DesktopHomeItemSecurityKey,
    DesktopHomeItemDetector,
    DesktopHomeItemTotp,
    DesktopHomeItemTorch,
    DesktopHomeItemTimer,
    DesktopHomeItemMacros,
    DesktopHomeItemClock,
    DesktopHomeItemQr,
    DesktopHomeItemFindMy,
    DesktopHomeItemBeacon,
    DesktopHomeItemAdvanced,
    DesktopHomeItemSignalLock,
    // Appended last: home_order stores raw enum values in /int settings
    DesktopHomeItemApps,
    DesktopHomeItemNumber,
} DesktopHomeItemId;

#define DESKTOP_HOME_ITEM_COUNT    (16)
#define DESKTOP_HOME_ITEM_ALL_MASK ((uint32_t)((1UL << DESKTOP_HOME_ITEM_COUNT) - 1UL))
#define DESKTOP_HOME_ITEM_BIT(id)  ((uint32_t)(1UL << (uint32_t)(id)))

/** Looks the lock screen and the home saver can wear.
 *
 * The values are stored in DesktopSettings::lock_style, so append new looks
 * at the end and never renumber existing ones.
 */
typedef enum {
    DesktopLockStyleClock, /**< Time centred with the Kinetic label (default) */
    DesktopLockStyleMinimal, /**< Just the time */
    DesktopLockStyleCard, /**< Time and a custom message in a card */
    DesktopLockStyleDots, /**< Time over a dotted pattern */
    DesktopLockStyleNumber,
} DesktopLockStyle;

#define DESKTOP_LOCK_MESSAGE_MAX (32)

/** Catalog entry for a home screen item */
typedef struct {
    const char* label; /**< Row label, short enough for the 64 px portrait launcher */
    const char* app; /**< Built-in app name or .fap path, NULL for Advanced */
    const char* args; /**< Launch arguments, or NULL */
} DesktopHomeItemInfo;

typedef struct {
    char name_or_path[128];
} FavoriteApp;

typedef struct {
    uint32_t auto_lock_delay_ms;
    uint8_t dummy_mode;
    uint8_t display_clock;
    FavoriteApp favorite_apps[FavoriteAppNumber];
    FavoriteApp dummy_apps[DummyAppNumber];
    uint8_t lock_screen_enabled;
    uint8_t home_order[DESKTOP_HOME_ITEM_COUNT];
    uint32_t home_visible_mask;
    // Appended in v14: the lock screen / saver look and its custom message
    uint8_t lock_style;
    char lock_message[DESKTOP_LOCK_MESSAGE_MAX];
} DesktopSettings;

void desktop_settings_load(DesktopSettings* settings);
void desktop_settings_save(const DesktopSettings* settings);

/** Restore the default home screen items, order and visibility */
void desktop_settings_reset_home(DesktopSettings* settings);

/** Restore the default lock screen look and clear its custom message */
void desktop_settings_reset_lock(DesktopSettings* settings);

/** Make home_order a permutation of 0..DESKTOP_HOME_ITEM_COUNT-1 and keep at
 * least Advanced visible.
 */
void desktop_settings_sanitize_home(DesktopSettings* settings);

/** Get the catalog entry for a home screen item, or NULL if id is out of range */
const DesktopHomeItemInfo* desktop_settings_home_item(uint32_t id);
