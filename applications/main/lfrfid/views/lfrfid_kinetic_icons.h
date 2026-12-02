#pragma once

#include <gui/canvas.h>
#include <storage/storage.h>

/**
 * KineticOS tag icons: eight 24 x 24 one-bit glyphs the user picks per saved tag.
 *
 * The choice lives in a sidecar map, LFRFID_KINETIC_ICONS_PATH, as one `TagName=Icon`
 * line per tag. The .rfid files are never touched, so they stay compatible with stock
 * Flipper firmware and companion apps. Tags without a line use LfRfidKineticIconCard.
 */

#define LFRFID_KINETIC_ICON_SIZE  24
#define LFRFID_KINETIC_ICONS_PATH EXT_PATH("lfrfid/.kinetic_icons")

typedef enum {
    LfRfidKineticIconCard, /**< Access card (default) */
    LfRfidKineticIconKey, /**< Key fob */
    LfRfidKineticIconHome, /**< House or apartment */
    LfRfidKineticIconOffice, /**< Office building */
    LfRfidKineticIconCar, /**< Garage or car */
    LfRfidKineticIconLock, /**< Padlock */
    LfRfidKineticIconStar, /**< Favorite */
    LfRfidKineticIconBolt, /**< Badge */
    LfRfidKineticIconCount,
} LfRfidKineticIcon;

/** Short display name, such as "Card". */
const char* lfrfid_kinetic_icon_get_name(LfRfidKineticIcon icon);

/** Step through the icons with wrap-around; `step` is usually -1 or +1. */
LfRfidKineticIcon lfrfid_kinetic_icon_cycle(LfRfidKineticIcon icon, int32_t step);

/** Draw a tag icon with its top-left corner at (x, y). */
void lfrfid_kinetic_icon_draw(Canvas* canvas, int32_t x, int32_t y, LfRfidKineticIcon icon);

/** Draw the 24 x 24 warning triangle used for write errors. */
void lfrfid_kinetic_icon_draw_warning(Canvas* canvas, int32_t x, int32_t y);

/** Look up the icon saved for `tag_name`. Returns LfRfidKineticIconCard if none. */
LfRfidKineticIcon lfrfid_kinetic_icon_load(Storage* storage, const char* tag_name);

/** Save the icon for `tag_name`. Saving the default Card icon removes the line. */
bool lfrfid_kinetic_icon_store(Storage* storage, const char* tag_name, LfRfidKineticIcon icon);
