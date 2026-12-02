#pragma once

#include <gui/view.h>
#include <gui/icon.h>
#include <input/input.h>

// Portrait (64 x 128) KineticOS status screen used by the NFC app in KineticOS mode:
// scanning, reading, writing, emulating and short result cards (Saved, Deleted, Done).
//
//   y   0..15  Header title + rule
//   y  19..33  Optional status chip (filled = active, outlined = neutral)
//   y  40..63  24 x 24 icon: an asset icon or a user-chosen card icon, optional animation
//   y  72..    Name line (FontPrimary), detail lines (FontSecondary), optional icon picker
//   y 104..111 Optional hint line
//   y 116..127 Footer icons: center = OK, right = Back
//
// Back is never consumed, so it reaches the scene manager.

/** User-selectable card icons, drawn with canvas_draw_xbm. Index values are persisted. */
typedef enum {
    KineticCardIconCard,
    KineticCardIconKey,
    KineticCardIconHome,
    KineticCardIconOffice,
    KineticCardIconTransit,
    KineticCardIconLock,
    KineticCardIconStar,
    KineticCardIconBolt,
    KineticCardIconCount,
} KineticCardIcon;

typedef enum {
    KineticStatusAnimationNone,
    KineticStatusAnimationPulse, /**< Expanding frame around the icon: scanning, reading. */
    KineticStatusAnimationSignal, /**< Arcs on both sides of the icon: emulating. */
} KineticStatusAnimation;

typedef struct KineticStatus KineticStatus;

/** Called on a short press of OK, Left or Right. */
typedef void (*KineticStatusInputCallback)(void* context, InputKey key);

/** Called once when the timeout set with kinetic_status_set_timeout expires. */
typedef void (*KineticStatusTimeoutCallback)(void* context);

KineticStatus* kinetic_status_alloc(void);

void kinetic_status_free(KineticStatus* status);

View* kinetic_status_get_view(KineticStatus* status);

/** Clears every field, the animation, the timeout and the callbacks. */
void kinetic_status_reset(KineticStatus* status);

void kinetic_status_set_title(KineticStatus* status, const char* title);

/** Shows a chip below the header. NULL hides it. */
void kinetic_status_set_chip(KineticStatus* status, const char* label, bool filled);

/** Draws a 24 x 24 asset icon. Replaces any card icon. */
void kinetic_status_set_icon(KineticStatus* status, const Icon* icon);

/** Draws one of the user-selectable card icons. Replaces any asset icon. */
void kinetic_status_set_card_icon(KineticStatus* status, KineticCardIcon icon);

KineticCardIcon kinetic_status_get_card_icon(KineticStatus* status);

/** Name line under the icon, fitted to the content column. NULL hides it. */
void kinetic_status_set_text(KineticStatus* status, const char* text);

/** Centered detail lines under the name; '\n' starts a new line. NULL hides them. */
void kinetic_status_set_detail(KineticStatus* status, const char* detail);

/** Shows "< Icon name >" under the detail lines for the current card icon. */
void kinetic_status_set_picker(KineticStatus* status, bool show);

/** One line of body text above the footer. NULL hides it. */
void kinetic_status_set_hint(KineticStatus* status, const char* hint);

/** Footer icons for OK (center) and Back (right). NULL leaves a slot empty. */
void kinetic_status_set_footer(KineticStatus* status, const Icon* center, const Icon* right);

void kinetic_status_set_animation(KineticStatus* status, KineticStatusAnimation animation);

void kinetic_status_set_input_callback(
    KineticStatus* status,
    KineticStatusInputCallback callback,
    void* context);

/** One-shot timeout armed when the view is shown. 0 ms disables it. */
void kinetic_status_set_timeout(
    KineticStatus* status,
    uint32_t timeout_ms,
    KineticStatusTimeoutCallback callback,
    void* context);

/** Short display name of a card icon, such as "Transit". */
const char* kinetic_card_icon_get_name(KineticCardIcon icon);
