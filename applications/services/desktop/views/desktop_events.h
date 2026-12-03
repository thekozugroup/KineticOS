#pragma once

typedef enum {
    DesktopMainEventLock,
    DesktopMainEventOpenLockMenu,
    DesktopMainEventOpenMenu,
    DesktopMainEventOpenPowerOff,
    DesktopMainEventReadNfc,
    DesktopMainEventReadRfid,
    DesktopMainEventOpenRemotes,
    DesktopMainEventOpenSecurityKey,
    DesktopMainEventOpenStockNfc,
    DesktopMainEventOpenStockRfid,
    DesktopMainEventOpenStockInfrared,
    DesktopMainEventOpenStockSubGhz,
    DesktopMainEventOpenStockIbutton,
    DesktopMainEventOpenStockGpio,
    // Apps opens a flat page inside the launcher view; the scene only sees
    // DesktopMainEventLaunchStagedApp when a row is taken.
    DesktopMainEventOpenAppsPage,
    DesktopMainEventLaunchStagedApp,
    DesktopMainEventOpenLauncher,
    DesktopMainEventOpenAdvancedPage,
    DesktopMainEventRotateLauncher,
    DesktopMainEventReloadLauncherView,

    DesktopLockedEventUnlocked,
    DesktopLockedEventUpdate,
    DesktopLockedEventShowPinInput,

    DesktopPinInputEventResetWrongPinLabel,
    DesktopPinInputEventUnlocked,
    DesktopPinInputEventUnlockFailed,
    DesktopPinInputEventBack,

    DesktopPinTimeoutExit,

    DesktopLockMenuEventLock,
    DesktopLockMenuEventDummyModeOn,
    DesktopLockMenuEventDummyModeOff,
    DesktopLockMenuEventStealthModeOn,
    DesktopLockMenuEventStealthModeOff,

    DesktopSlideshowCompleted,
    DesktopSlideshowPoweroff,

    DesktopHwMismatchExit,

    DesktopEnclaveExit,

    // Global events
    DesktopGlobalBeforeAppStarted,
    DesktopGlobalAfterAppFinished,
    DesktopGlobalAutoLock,
    DesktopGlobalApiUnlock,
    DesktopGlobalSaveSettings,
    DesktopGlobalReloadSettings,

    // Home screen item launch: DesktopMainEventOpenHomeItem + DesktopHomeItemId
    DesktopMainEventOpenHomeItem = 0x1000,
} DesktopEvent;
