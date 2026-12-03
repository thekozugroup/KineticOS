/**
 * @file kinetic_portrait.h
 * GUI: KineticOS portrait drawing helpers (internal, not part of the SDK).
 *
 * Shared by the stock GUI modules so every screen renders in the 64 x 128
 * portrait canvas (ViewOrientationVertical) with the Kinetic UI Kit look:
 * title at x = 4 with a rule at y = 15, radius 4 pills, centered column at x = 32.
 */
#pragma once

#include <gui/canvas.h>
#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KINETIC_PORTRAIT_WIDTH      (64)
#define KINETIC_PORTRAIT_HEIGHT     (128)
#define KINETIC_PORTRAIT_CENTER     (32)
#define KINETIC_PORTRAIT_MARGIN     (4)
#define KINETIC_PORTRAIT_COLUMN     (56)
#define KINETIC_PORTRAIT_CONTENT_Y  (19)
#define KINETIC_PORTRAIT_BUTTON_H   (12)
#define KINETIC_PORTRAIT_BUTTON_GAP (1)

typedef enum {
    KineticPortraitButtonLeft,
    KineticPortraitButtonCenter,
    KineticPortraitButtonRight,
} KineticPortraitButton;

/** True when the view renders in a portrait canvas */
bool kinetic_portrait_is_vertical(const Canvas* canvas);

/** Title at x = 4 (baseline 12) and rule at y = 15. Returns the first content y. */
int32_t kinetic_portrait_header(Canvas* canvas, const char* title);

/** Word-wrapped text block. y is the top of the first line.
 *
 * @return     y below the last drawn line
 */
int32_t kinetic_portrait_text(
    Canvas* canvas,
    Font font,
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t bottom,
    Align horizontal,
    const char* text);

/** Height a kinetic_portrait_text block would take (no drawing) */
int32_t kinetic_portrait_text_height(Canvas* canvas, Font font, int32_t width, const char* text);

/** One full-width 12 px pill button row with key glyph, top at y */
void kinetic_portrait_button(
    Canvas* canvas,
    int32_t y,
    KineticPortraitButton button,
    const char* label);

/** Stack up to three button rows (left, center, right) from the bottom edge.
 *  NULL or empty labels are skipped.
 *
 * @return     y of the top of the stack (canvas height when nothing drawn)
 */
int32_t kinetic_portrait_buttons(
    Canvas* canvas,
    const char* left,
    const char* center,
    const char* right);

/** Height needed by kinetic_portrait_buttons for the given number of rows */
int32_t kinetic_portrait_buttons_height(size_t count);

/** Whether a multiline string drawn at x with the given alignment stays inside
 *  the portrait width (font must already be set on the canvas). */
bool kinetic_portrait_text_fits(Canvas* canvas, int32_t x, Align horizontal, const char* text);

#ifdef __cplusplus
}
#endif
