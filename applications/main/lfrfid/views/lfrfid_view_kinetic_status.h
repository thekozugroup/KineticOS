#pragma once
#include <gui/view.h>
#include <gui/icon.h>
#include "lfrfid_kinetic_icons.h"

/**
 * KineticOS portrait (64 x 128) status and action screen for 125 kHz RFID.
 *
 * One view covers Emulate, Write, Card Found, the Icon picker and the Saved, Written
 * and Deleted confirmations. Content stacks in a single column under the header:
 * chip, 24 x 24 glyph, title, body lines and a hint, or up to four action rows.
 */

#define LFRFID_KINETIC_STATUS_MAX_ACTIONS 4

typedef struct LfRfidKineticStatus LfRfidKineticStatus;

typedef enum {
    LfRfidKineticStatusEventOk, /**< OK pressed (actions: run the focused row) */
    LfRfidKineticStatusEventPrev, /**< Left (or Up without actions) */
    LfRfidKineticStatusEventNext, /**< Right (or Down without actions) */
    LfRfidKineticStatusEventDismiss, /**< Timeout elapsed or any key with dismiss on key */
} LfRfidKineticStatusEvent;

typedef void (*LfRfidKineticStatusCallback)(void* context, LfRfidKineticStatusEvent event);

typedef enum {
    LfRfidKineticGlyphNone,
    LfRfidKineticGlyphTag, /**< The tag's user-chosen icon */
    LfRfidKineticGlyphCheck, /**< Success check mark */
    LfRfidKineticGlyphWarning, /**< Warning triangle */
} LfRfidKineticGlyph;

LfRfidKineticStatus* lfrfid_kinetic_status_alloc(void);

void lfrfid_kinetic_status_free(LfRfidKineticStatus* status);

View* lfrfid_kinetic_status_get_view(LfRfidKineticStatus* status);

/** Clear all content, stop timers and drop the callback. */
void lfrfid_kinetic_status_reset(LfRfidKineticStatus* status);

void lfrfid_kinetic_status_set_callback(
    LfRfidKineticStatus* status,
    LfRfidKineticStatusCallback callback,
    void* context);

void lfrfid_kinetic_status_set_header(LfRfidKineticStatus* status, const char* header);

/** Square status chip. Filled marks an active state, outlined a neutral one. NULL hides it. */
void lfrfid_kinetic_status_set_chip(LfRfidKineticStatus* status, const char* label, bool filled);

void lfrfid_kinetic_status_set_glyph(LfRfidKineticStatus* status, LfRfidKineticGlyph glyph);

void lfrfid_kinetic_status_set_tag_icon(LfRfidKineticStatus* status, LfRfidKineticIcon icon);

/** Animated signal ripples around the glyph (emulating, writing). */
void lfrfid_kinetic_status_set_ripples(LfRfidKineticStatus* status, bool ripples);

/** Title in FontPrimary, falling back to FontSecondary when it is wider than 56 px. */
void lfrfid_kinetic_status_set_title(LfRfidKineticStatus* status, const char* title);

/** Draw Left and Right arrows beside the title (icon picker). */
void lfrfid_kinetic_status_set_title_arrows(LfRfidKineticStatus* status, bool arrows);

/** Body text in FontSecondary; '\n' starts a new centered line. */
void lfrfid_kinetic_status_set_body(LfRfidKineticStatus* status, const char* body);

/** One hint line just above the footer. */
void lfrfid_kinetic_status_set_hint(LfRfidKineticStatus* status, const char* hint);

/** Footer: left slot text (position or result), center and right icons. NULL leaves a slot empty. */
void lfrfid_kinetic_status_set_footer(
    LfRfidKineticStatus* status,
    const char* left,
    const Icon* center,
    const Icon* right);

/** Add an action row (Up/Down focus, OK runs). Up to LFRFID_KINETIC_STATUS_MAX_ACTIONS. */
void lfrfid_kinetic_status_add_action(LfRfidKineticStatus* status, const char* label);

void lfrfid_kinetic_status_set_selected(LfRfidKineticStatus* status, size_t index);

size_t lfrfid_kinetic_status_get_selected(LfRfidKineticStatus* status);

/** Any key other than Back sends LfRfidKineticStatusEventDismiss. */
void lfrfid_kinetic_status_set_dismiss_on_key(LfRfidKineticStatus* status, bool dismiss);

/** Send LfRfidKineticStatusEventDismiss `timeout_ms` after the view is shown. 0 disables it. */
void lfrfid_kinetic_status_set_timeout(LfRfidKineticStatus* status, uint32_t timeout_ms);
