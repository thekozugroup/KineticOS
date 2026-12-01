#pragma once

/**
 * Shared drawing helpers for the 64 x 128 portrait layouts.
 *
 * Layout grid used by every view:
 *   y   0..15   header: title at y = 4, FontPrimary, centered, rule at y = 15
 *   y  18..30   status chip (optional)
 *   y  ..111    content
 *   y 116..127  footer: OK action icon centered, Back icon at the right
 */

#include <gui/canvas.h>
#include <gui/icon.h>
#include <gui/view.h>

#define FMF_UI_WIDTH         (64)
#define FMF_UI_HEIGHT        (128)
#define FMF_UI_CONTENT_TOP   (18)
#define FMF_UI_CHIP_HEIGHT   (13)
/** Horizontal padding inside a status chip, each side. */
#define FMF_UI_CHIP_PADDING  (8)
#define FMF_UI_FOOTER_Y      (116)
#define FMF_UI_FOOTER_OK_X   (26)
#define FMF_UI_FOOTER_BACK_X (49)

typedef void (*FmfViewCallback)(void* context, uint32_t event);

void fmf_ui_title(Canvas* canvas, const char* title);

/** Status chip centered at the given top edge. Filled marks an active or
 * positive state; outlined marks a neutral or inactive one. */
void fmf_ui_chip(Canvas* canvas, int32_t y, const char* text, bool filled);

/** Footer icons. Pass NULL to leave a slot empty. */
void fmf_ui_footer(Canvas* canvas, const Icon* ok_icon, const Icon* back_icon);

/** Four signal bars, 15 x 9 px, top-left at x, y. */
void fmf_ui_rssi_bars(Canvas* canvas, int32_t x, int32_t y, int8_t rssi_dbm);
