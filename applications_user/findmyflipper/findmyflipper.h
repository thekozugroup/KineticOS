#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/widget.h>

#include "findmyflipper_hal.h"
#include "scenes/findmyflipper_scene.h"
#include "views/fmf_menu_view.h"
#include "views/fmf_beacon_view.h"
#include "views/fmf_scanner_view.h"
#include "views/fmf_pair_view.h"

typedef enum {
    FindMyFlipperViewMenu,
    FindMyFlipperViewBeacon,
    FindMyFlipperViewScanner,
    FindMyFlipperViewPair,
    FindMyFlipperViewWidget,
} FindMyFlipperView;

typedef enum {
    /* Menu rows use their index, starting at 0. */
    FindMyFlipperEventMenuBase = 0,
    FindMyFlipperEventBeaconApply = 100,
    FindMyFlipperEventScanRefresh,
} FindMyFlipperEvent;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;

    FmfMenuView* menu_view;
    FmfBeaconView* beacon_view;
    FmfScannerView* scanner_view;
    FmfPairView* pair_view;
    Widget* widget;

    /* Mode the user asked for. The radio's real mode comes from the HAL. */
    FmfBeaconMode requested_mode;
} FindMyFlipper;

/** Shared by every view: forwards a view event to the scene manager. */
void findmyflipper_view_event(void* context, uint32_t event);
