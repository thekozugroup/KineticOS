# KineticOS installation and rollback guide

KineticOS is a fork of official Flipper Zero firmware 1.5.1. It installs the same way as an official update package, and you can return to official firmware at any time.

## 1. Current readiness

| Area | Status |
| --- | --- |
| Firmware build | Builds cleanly. Local tag `kineticos-0.1.0`. |
| SDK | Original SDK 88.2 symbol table kept. Metronome 1.4 and Pomodoro Timer 1.5 ran against it. |
| Radio | Official radio transmit policy kept. |
| Emulator (QEMU) | Verified boot, lock screen, launcher, NFC and RFID reads with virtual tags, IR remotes and sending, and USB U2F user presence, test sign-in and cancellation. |
| Physical Flipper Zero | **Not yet tested.** No hardware trial has been run. |
| Android companion app | Screens built and tested on the JVM against an in-memory device. Real Bluetooth pairing with a Flipper has not been tested. |

The emulator checks firmware behavior and simulated input. Screen legibility in daylight, button feel, and real NFC, RFID and IR range can only be checked on the device.

For the first hardware trial:

- Back up the entire microSD card to your computer.
- Use a spare microSD card for the trial, and keep your everyday card aside.
- Keep an official firmware package on hand for rollback (see section 5).

## 2. Before you start

- [ ] Battery at 30% or more.
- [ ] microSD card inserted. The updater runs from the card.
- [ ] `/ext` backed up to your computer, especially:
  - `/ext/u2f` — security key registrations. Without these files, existing 2FA sign-ins will not work.
  - `/ext/nfc` — saved NFC cards
  - `/ext/infrared` — saved remotes
  - `/ext/lfrfid` — saved RFID cards
  - `/ext/subghz` — saved Sub-GHz signals
- [ ] Package checksum matches.

The package is `dist/kineticos-f7-update.tgz` in the KineticOS checkout. Check it before installing:

```sh
shasum -a 256 dist/kineticos-f7-update.tgz
```

Expected:

```
d712055eb4c34e556bdc49d4dfaa1bc20d69ceba6a846c4eff320849603778c2
```

If the value differs, do not install. Rebuild with `./fbt updater_package` and check the new hash against the build notes.

## 3. Install KineticOS

Choose one option. All three run the same updater on the Flipper. During the update the screen shows progress and the device restarts on its own. Do not unplug it or remove the microSD card until the launcher appears.

### Option A — qFlipper (recommended)

1. Open qFlipper on your computer.
2. Connect the Flipper over USB and wait for it to appear.
3. Click **Install from file**.
4. Select `dist/kineticos-f7-update.tgz`.
5. Wait for the Flipper to restart.

### Option B — Flipper Lab (Chrome or Edge)

1. Open [lab.flipper.net](https://lab.flipper.net) in Chrome or Edge. WebUSB is not available in Safari or Firefox.
2. Click **Connect** and choose the Flipper.
3. Open the firmware update section and choose to install from a local file.
4. Select `dist/kineticos-f7-update.tgz`.
5. Wait for the Flipper to restart.

### Option C — microSD card only

1. Extract the archive on your computer:

   ```sh
   tar xzf dist/kineticos-f7-update.tgz
   ```

   This creates `f7-update-local/`, which holds `update.fuf`, `firmware.dfu`, `updater.bin`, `radio.bin`, `resources.ths` and `splash.bin`.
2. Copy the contents of `f7-update-local/` to `/ext/update/kineticos/` on the microSD card. Keep all six files together.
3. Put the card back in the Flipper.
4. On the Flipper, open the file browser, go to `/ext/update/kineticos/`, select `update.fuf`, and choose **Run in App**.
5. Wait for the Flipper to restart.

### After install

The Flipper should open to **Read NFC · Read RFID · Remotes · 2FA Key · Advanced**. If the lock screen appears first, press Back three times, or enter your PIN if you set one.

## 4. First-party apps (`.fap`)

These apps run from the microSD card. After installing, open **Apps** and check whether they are already listed. If not, copy them from the build output:

| App | Build output | Copy to |
| --- | --- | --- |
| BLE Beacon | `build/f7-firmware-D/.extapps/blebeacon.fap` | `/ext/apps/Bluetooth/` |
| Find My Device | `build/f7-firmware-D/.extapps/findmyflipper.fap` | `/ext/apps/Bluetooth/` |

Copy with qFlipper's file manager, Flipper Lab, or a card reader.

`kinetic_clock.fap` and `kinetic_qr.fap` are not built yet. When they are, copy them to `/ext/apps/Tools/`.

Third-party apps must be built against SDK 88.2. Rebuild any app whose imports differ.

## 5. Return to official firmware

Installing KineticOS does not change the Flipper's recovery path. The STM32 DFU bootloader lives in read-only system memory, and the update package does not alter it. You can always restore official firmware.

### With qFlipper

1. Connect the Flipper and open qFlipper.
2. Choose the **Release** channel and click **Update** (shown as **Reinstall** when qFlipper sees custom firmware).

qFlipper installs the current official release, which may be newer than 1.5.1. To return to exactly 1.5.1, download the official 1.5.1 update package from the [release page](https://github.com/flipperdevices/flipperzero-firmware/releases/tag/1.5.1) and use **Install from file** instead.

Your files in `/ext` stay on the card. Settings stored on internal flash may reset.

### If the Flipper does not start (recovery mode)

1. Hold **Left** and **Back** together for about 5 seconds until the Flipper restarts.
2. Release **Back** and keep holding **Left** for another 5 seconds. The screen stays blank. This is recovery (DFU) mode.
3. Connect USB and open qFlipper. It detects the device in recovery mode and offers **Repair**, which installs official firmware.

## 6. Android companion app

The companion app is a debug build. It is not signed for release or distributed through a store. It needs Android 8.0 (API 26) or later.

1. On the phone, turn on **Developer options** and **USB debugging**.
2. Connect the phone to your computer and accept the debugging prompt on the phone.
3. Install from the `KineticOS-companion` checkout:

   ```sh
   adb install -r app/build/outputs/apk/debug/app-debug.apk
   ```

   If the APK is missing, build it first with `./gradlew assembleDebug` (see the companion README for the JDK 21 setup).
4. Open **KineticOS Companion**.

The app starts with an in-memory demo device. To connect to a real Flipper:

1. On the **Dashboard**, turn off **Use fake transport**. The row then reads "Debug: real Bluetooth device".
2. Allow the Bluetooth permission when asked.
3. Choose your Flipper in the Android device chooser. The app remembers it for next time.

Real Bluetooth pairing and most device calls have not yet been tested against hardware. Some screens still use demo data. See `docs/TODO-rpc-hooks.md` in the companion repository for what is not connected yet.

To remove the app: `adb uninstall com.kineticos.companion`.
