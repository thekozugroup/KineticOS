#pragma once
#include <gui/view.h>

typedef enum {
    LfRfidReadAsk,
    LfRfidReadPsk,
    LfRfidReadAskOnly,
    LfRfidReadPskOnly
} LfRfidReadViewMode;

/** What the coil currently senses (KineticOS portrait read screen). */
typedef enum {
    LfRfidReadSenseIdle, /**< Searching: nothing near the coil */
    LfRfidReadSenseNear, /**< Field load changed: a tag is near the coil */
    LfRfidReadSenseCard, /**< A protocol decoder locked on: reading the tag */
} LfRfidReadSense;

typedef struct LfRfidReadView LfRfidReadView;

typedef void (*LfRfidReadViewOkCallback)(void* context);

LfRfidReadView* lfrfid_view_read_alloc(void);

void lfrfid_view_read_free(LfRfidReadView* read_view);

View* lfrfid_view_read_get_view(LfRfidReadView* read_view);

void lfrfid_view_read_set_read_mode(LfRfidReadView* read_view, LfRfidReadViewMode mode);

/**
 * Report a sense change from the read worker. LfRfidReadSenseNear and LfRfidReadSenseCard
 * are tracked separately and set or cleared with `active`; LfRfidReadSenseIdle clears both.
 */
void lfrfid_view_read_set_sense(LfRfidReadView* read_view, LfRfidReadSense sense, bool active);

/** Current sense state shown on screen (Card beats Near beats Idle). */
LfRfidReadSense lfrfid_view_read_get_sense(LfRfidReadView* read_view);

/** Set a callback for a short OK press (KineticOS portrait: open Saved). NULL disables it. */
void lfrfid_view_read_set_ok_callback(
    LfRfidReadView* read_view,
    LfRfidReadViewOkCallback callback,
    void* context);
