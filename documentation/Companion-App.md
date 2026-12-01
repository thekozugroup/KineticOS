# KineticOS companion app for Android

This is the product specification for a phone app that operates a KineticOS Flipper Zero. Nothing here exists yet. It contains no code and no build plan. The [development plan](KineticOS.md), the [UI Kit](UI-Kit.md), and the [Find My Flipper plan](FindMyFlipper.md) set the constraints it works within.

The bar is the same as the firmware's: a person who has never read a manual connects once, and from then on the phone shows the device's state and does the obvious thing in one tap.

## What the firmware gives the app

Every feature below is built on something that exists in this repository. Checked on 2026-12-01.

| Fact | Evidence | What it means for the app |
| --- | --- | --- |
| The device speaks a protobuf RPC, version 0.25 | `assets/protobuf/*.proto`, `assets/protobuf/Changelog`, `applications/services/rpc/` | One protocol covers device info, power, clock, storage, app control, screen, input, and update. KineticOS has not changed it, so the app also works with stock firmware 1.5.1. |
| RPC runs over a Bluetooth LE serial profile and over USB | `targets/f7/ble_glue/profiles/serial_profile.c`, `applications/services/bt/bt_service/bt.c`, `applications/services/rpc/rpc_cli.c` | The radio is Bluetooth LE only. There is no Bluetooth Classic serial link: the STM32WB55 has no BR/EDR radio. Bluetooth LE is the main transport and USB is a later option. |
| Pairing shows a 6-digit code on the Flipper | `serial_profile.c` sets `GapPairingPinCodeShow`; `bt.c` draws "Pairing code" | The first connection needs the device in hand. Bonds are stored in `/int/.bt.keys`. |
| The radio stack is peripheral only | `fbt_options.py` sets `COPRO_STACK_TYPE = "ble_light"` | The Flipper cannot scan. The phone can, so every finding feature runs on the phone side. |
| Storage RPC: list, stat, read, write, delete, mkdir, rename, md5sum, info, timestamp, tar extract, and backup or restore of `/int` | `storage.proto`, `rpc_storage.c` | A file manager and a verified backup are possible without new firmware. |
| System RPC: device info, power info, get and set date and time, audiovisual alert, reboot, update | `system.proto`, `rpc_system.c` | Dashboard, clock sync, "ring my Flipper", and starting an update are possible without new firmware. |
| GUI RPC: screen stream with an orientation field, input events, virtual display | `gui.proto`, `rpc_gui.c` | The phone can mirror the 64 × 128 portrait screen and press the device's buttons. |
| App RPC: start, load file, button press and release, exit, error | `application.proto`; RPC scenes in `applications/main/infrared`, `nfc`, `lfrfid`, `ibutton`, `subghz` | The phone can send a named button from a saved `.ir` file without going through the device's screens. |
| Desktop RPC: lock status and unlock | `desktop.proto`, `rpc_desktop.c` | The app can show whether the device is locked. Remote unlock is not offered until its behaviour with a PIN is checked (see Open questions). |
| There is no log message in the RPC | `flipper.proto` | Firmware logs come over the CLI, not RPC. A bug report from the phone cannot include them. |
| Saved items are plain-text Flipper File Format files on the microSD | `documentation/file_formats/`; `/ext/nfc`, `/ext/lfrfid`, `/ext/infrared`, `/ext/subghz`, `/ext/ibutton`, `/ext/badusb` | The phone can preview a file's type, name, and fields without the device parsing it. |
| U2F data lives in `/ext/u2f`, encrypted with the device's unique enclave key | `applications/main/u2f/u2f_data.c` | U2F files restore only to the same Flipper. They cannot be synced or moved to another device. |
| Settings live in `/int`: `.desktop.settings`, `.bt.settings`, `.notification.settings`, `.infrared.settings`, and others | `*_settings_filename.h` | Settings are backed up as a unit through the `/int` backup request, not edited field by field. |
| Third-party apps are `.fap` files under `/ext/apps/<Category>/` | [AppsOnSDCard.md](AppsOnSDCard.md), [Apps-Library.md](Apps-Library.md) | Installing an app is a file copy. It must match SDK 88.2. |
| OTA installs from an update folder on the microSD named by a manifest | [OTA.md](OTA.md), `UpdateRequest` and its result codes in `system.proto` | The phone uploads a package and asks the device to install it. The device does its own `/int` backup and integrity checks. |
| `applications_user/blebeacon` advertises the device name and stops after 5 minutes | [KineticOS.md](KineticOS.md) | Useful as a "make me visible" switch the owner sets on the device. The app does not need it while bonded. |
| `applications_user/findmyflipper` is a skeleton with a stubbed radio; the contact poster and Kinetic Pair are unbuilt | [FindMyFlipper.md](FindMyFlipper.md) | The phone parts of those two features wait for the firmware parts. |

## Features

Each feature states why it earns its place. Wireframes are portrait sketches, and the names, sizes, versions, and times in them are placeholders. `[ Label ]` is a control with rounded corners, `|Label|` is a square status chip, and the bottom block is the thumb zone.

### 1. Connect

Why: everything depends on it, and it is where most companion apps lose people. The first run asks for one system permission, finds the Flipper, and has the user copy nothing more than the six digits the device shows.

- Uses Android's companion device pairing dialog, so the app asks for nearby-device access only and never for location.
- After bonding, the app reconnects on its own when opened. It does not hold a background connection in the MVP, so it adds no battery drain on either side while closed.
- The compatibility gate reads the protobuf version. An older or newer device gets a plain sentence and a read-only dashboard; it is never refused silently.

```text
+------------------------------+
| Kinetic                      |
| ---------------------------- |
|                              |
| Connect your Flipper         |
|                              |
| Turn on Bluetooth on the     |
| device: Settings › Bluetooth |
|                              |
| |Searching|                  |
|                              |
|                              |
|                              |
| [      Find my device      ] |
|                              |
+------------------------------+

+------------------------------+
| Pair                         |
| ---------------------------- |
| Your Flipper is showing six  |
| digits. Type them into the   |
| Android pairing prompt.      |
|                              |
| |Waiting for code|           |
|                              |
|                              |
|            Cancel            |
+------------------------------+
```

The code entry itself is Android's own pairing prompt, so the app never handles the digits.

### 2. Home and device status

Why: the Flipper's own status bar is a few pixels on a one-bit screen, and the portrait launcher has no room for storage or version detail. The phone answers "is it charged, is the card healthy, is it up to date, is its clock right" at a glance.

- Battery level, charging state, and battery health from power info. Firmware version, branch, and hardware target from device info. Free and total space for the microSD and internal storage from storage info.
- The clock is set from the phone on every connection. The lock screen and saver show only the time, the clock is lost when the battery drains fully, and the planned rotating beacon needs a clock both sides agree on. This is automatic, with a line saying when it last happened.
- Home is a single column of rows, the same shape as the device launcher. There is no tab bar: with five destinations a list is faster to read and every row sits in thumb reach.

```text
+------------------------------+
| Kinetic                      |
| ---------------------------- |
| My Flipper                   |
| |Connected|  |82 %|          |
|                              |
| KineticOS 1.5.1 · f7         |
| Card 21.4 of 29.7 GB free    |
| Clock set 2 min ago          |
|                              |
| ---------------------------- |
| [ > Find                   ] |
| [ > Files                  ] |
| [ > Backup                 ] |
| [ > Device                 ] |
+------------------------------+
```

The Device row opens the full detail list (radio stack version, internal storage, battery health and temperature, protobuf version, lock state), a Rename field, Forget this device, and Reboot.

### 3. Find

Why: the most common loss is "it is somewhere in this room or this bag". The phone can scan and the Flipper can make noise, so this works today on stock RPC with no new firmware.

- **Ring.** Sends the stock audiovisual alert request. The device beeps, vibrates, and flashes. This needs a live connection.
- **Signal.** Shows the strength of the live link as four bars and a word (Far, Near, Here), updated about once a second. Bars match the scanner rows in the firmware app. The app does not show metres, because signal strength does not measure distance reliably.
- **Out of range.** Shows when the phone last had a connection, from a record kept only on the phone. It shows no map and stores no place.
- **If found** (v1.1). Edits the owner contact text for the device's poster screen. This is the only finding feature that helps when a stranger has the device.

What it cannot do, stated on the screen when relevant: it cannot find a Flipper that is switched off or has Bluetooth off, and it cannot use other people's phones. [FindMyFlipper.md](FindMyFlipper.md) explains why neither Apple's nor Google's network is available.

```text
+------------------------------+
| Find                         |
| ---------------------------- |
| |In range|                   |
|                              |
|        ▂ ▄ ▆ _               |
|        Near                  |
|                              |
| Getting closer raises the    |
| bars. Walls lower them.      |
|                              |
|                              |
| [           Ring           ] |
|                              |
+------------------------------+

+------------------------------+
| Find                         |
| ---------------------------- |
| |Out of range|               |
|                              |
| Last connected               |
| Today 14:32                  |
|                              |
| It must be switched on with  |
| Bluetooth on to be found.    |
|                              |
| [        Search again      ] |
+------------------------------+
```

### 4. Files

Why: renaming a remote or deleting an old card on five buttons is slow, and the device's text keyboard is still landscape. A phone keyboard and a share sheet make housekeeping a few seconds of work. This is the feature people will open most after Home.

- Opens on the known folders by name, not on a raw tree: NFC, RFID, Remotes, Sub-GHz, iButton, Bad USB, Apps, Security key. A "Card" row at the end opens the whole microSD for people who want it.
- Each file shows its type, name, size, and date. Opening one shows the fields read from the Flipper File Format text, such as the tag technology and UID or the list of button names in a remote.
- Actions: rename, delete with confirmation, import from the phone, export through the Android share sheet, and new folder. Every transfer is checked with the device's md5sum request.
- Installing a third-party app is an import into `/ext/apps/<Category>/`. The app says that it must be built for SDK 88.2 and leaves the load check to the device.
- The Security key folder is read-only in the list. Its files only work on this Flipper, and the screen says so.
- There is no content editor in the MVP. Editing a file's fields invites corrupt saves and belongs with a format-aware editor later.

```text
+------------------------------+
| Files                        |
| ---------------------------- |
| [ NFC                  12  > ]
| [ RFID                  4  > ]
| [ Remotes               9  > ]
| [ Sub-GHz               3  > ]
| [ iButton               1  > ]
| [ Bad USB               2  > ]
| [ Apps                 31  > ]
| [ Security key             > ]
| [ Card                     > ]
+------------------------------+

+------------------------------+
| Living room TV               |
| ---------------------------- |
| |Remote|  |14 buttons|       |
|                              |
| Power · Vol up · Vol down    |
| Mute · Input · Menu · ...    |
|                              |
| 2.1 KB · 12 Nov 2026         |
|                              |
| [          Share           ] |
| [ Rename ]        [ Delete ] |
+------------------------------+
```

### 5. Backup and restore

Why: the development plan already tells the owner to back up the microSD and settings before a hardware trial. Saved cards, learned remotes, and settings are the only irreplaceable things on the device, and a microSD fails without warning.

- One tap makes one archive holding the chosen folders from the microSD and the device settings from the `/int` backup request. The user picks where it is saved with the system file picker. The app keeps no second copy.
- Restore reads an archive, shows what it contains and what it will overwrite, writes it back, verifies each file, and restarts the device when settings were restored.
- An optional passphrase encrypts the archive. Saved cards and Sub-GHz files are credentials.
- The Security key gets its own switch, off by default, with two sentences: the files work only on this Flipper, and restoring an old counter can make services reject the key.

```text
+------------------------------+
| Backup                       |
| ---------------------------- |
| |Last backup · 3 days ago|   |
|                              |
| [x] Saved cards and remotes  |
| [x] Settings                 |
| [x] Apps and their data      |
| [ ] Security key             |
|                              |
| About 48 MB · a few minutes  |
|                              |
| [        Back up now       ] |
|          Restore             |
+------------------------------+
```

### 6. Remotes on the phone (v1.1)

Why: Remotes is one of the five launcher workflows, and the 64 px screen shows two columns of tiles. The phone shows a whole remote at once while the Flipper sits on a shelf aimed at the appliance.

- Lists the `.ir` files in `/ext/infrared`. Opening one draws its buttons as tiles. A tap starts the Infrared app in RPC mode, loads the file, and sends a press and release.
- The device shows its own RPC screen while this is in use and returns to the launcher when the phone leaves the feature.
- The focused command is named below the grid and the result word (Sent) appears in the same place as on the device.

```text
+------------------------------+
| Living room TV               |
| ---------------------------- |
| |Ready|                      |
|                              |
| [ Power ]  [ Input ]         |
| [ Vol + ]  [ Ch +  ]         |
| [ Vol - ]  [ Ch -  ]         |
| [ Mute  ]  [ Menu  ]         |
|                              |
| Sent · Vol +                 |
+------------------------------+
```

### 7. Screen (v1.1)

Why: it reaches everything else. Any on-device app, including third-party ones, becomes usable from the phone with no per-app work. It also makes the one-bit screen large for anyone who struggles to read it, and it supplies the screenshot for a bug report.

- Mirrors the device screen in the orientation the stream reports, so portrait KineticOS views fill the phone and stock landscape tools rotate.
- A direction pad, OK, and Back sit in the thumb zone and send short, long, and repeat presses.
- Save screenshot stores a PNG through the share sheet.

```text
+------------------------------+
| Screen                       |
| ---------------------------- |
|        +-----------+         |
|        |  Kinetic  |         |
|        | Read NFC  |         |
|        | Read RFID |         |
|        | Remotes   |         |
|        | 2FA Key   |         |
|        | Advanced  |         |
|        +-----------+         |
|            [ ^ ]             |
|      [ < ] [OK ] [ > ]       |
|            [ v ]    [ Back ] |
+------------------------------+
```

### 8. Update (v1.1)

Why: updating today needs a computer or the official app, and KineticOS packages are not in the official update channel. Without this, staying current is the hardest thing about owning the firmware.

- The user chooses a KineticOS update package already on the phone. The app reads its manifest, checks the hardware target, checks the battery and free space, uploads the package to the microSD, and sends the update request.
- Each result code in `UpdateResponse` maps to one plain sentence and one next step.
- The app warns before installing a package whose manifest names a radio image. KineticOS keeps the stock radio stack.
- The device restarts several times. The app waits, reconnects, and confirms the new version on Home.
- The app does not download packages in v1.1. That keeps it free of network access (see Privacy).

```text
+------------------------------+
| Update                       |
| ---------------------------- |
| |Installed · 1.5.1-k3|       |
|                              |
| kineticos-1.5.1-k4.tgz       |
| For f7 · 4.2 MB              |
| Battery 82 % · OK            |
|                              |
| Keep the phone nearby. The   |
| Flipper restarts by itself.  |
|                              |
| [         Install          ] |
|        Choose another        |
+------------------------------+
```

### 9. Report a problem (v1.1)

Why: KineticOS is heading for its first hardware trial, and a report without the firmware version and screen state is rarely usable.

- Collects device info, power info, storage totals, the app version, an optional screenshot, and the user's note into one file, shows every line of it, and hands it to the share sheet. The user chooses where it goes.
- It cannot include firmware logs, because RPC does not carry them.

## Proposed features, judged

| Proposal | Verdict | Reason |
| --- | --- | --- |
| Device dashboard | Include, MVP | Three stock requests. It is the reason to open the app and the proof the link works. |
| File manager for NFC, RFID, IR, and U2F folders | Include, MVP | Highest daily value. The U2F folder is shown read-only because its files are bound to the device. |
| Remote control through RPC input events | Include, v1.1 | Useful and cheap, but nobody needs it to own the device. The IR remote through app RPC ships with it. |
| Remote NFC, RFID, iButton emulation and Sub-GHz send from the phone | Later | The RPC scenes exist. The value over pressing the device is small, and it deserves its own review against the transmit policy. |
| Lost-device finder: ring, signal, last connected | Include, MVP | Works on stock RPC today. |
| Lost-device finder: owner contact poster editor | Include, v1.1 | Depends on the firmware poster and its QR encoder, which are unbuilt. |
| Lost-device finder: rotating beacon and Kinetic Pair | Later | Depends on the beacon HAL, a pairing protocol, and probably a firmware service. Battery cost is unmeasured. |
| Last-seen place on a map | Exclude | Needs location permission and stores a location history. Last-connected time gives most of the value with none of the cost. |
| Saved-backup export and import | Include, MVP | A backup feature without restore is not a backup. Both ship together. |
| Firmware update by OTA package | Include, v1.1 | Needs the package format and a hardware-tested restart sequence first. A failed first update would cost more trust than a late one. |
| In-app firmware download | Later, opt-in | The only feature with a real case for network access. It should arrive as a visible switch after local-file update is proven. |
| Quick-log bug reporter | Include, v1.1, reduced | Ships as a local report file through the share sheet. No upload endpoint and no firmware logs. |
| Apps library browser | Later | `KineticOS-Apps` and its `catalog.json` do not exist yet. Until then, Files installs a `.fap` the user already has. |
| Profile switching (work, home) | Exclude | The firmware has no profile concept. Faking one by swapping settings files over RPC needs a restart and risks a half-applied state. Pinned favourites in Files cover the real need if it appears. |
| Key and credential sync | Exclude | Syncing needs a server or an account, and the things synced are access credentials. U2F keys cannot leave the device by design. Encrypted local backup covers loss and migration. |
| Remote unlock | Exclude for now | The request exists. Its interaction with a set PIN is unverified, and a phone that silently unlocks the device weakens the lock screen. |
| Notifications mirrored to the Flipper | Exclude | Needs notification access on the phone and a firmware display path. It is not a daily workflow in the development plan. |
| Accounts, analytics, crash upload | Exclude | Nothing in the app needs them. |

## Licence posture

Two facts differ from the working assumption and should be confirmed before any code is written.

- The official Android companion is [flipperdevices/Flipper-Android-App](https://github.com/flipperdevices/Flipper-Android-App). GitHub metadata and its `LICENSE` file say MIT, read on 2026-12-01. No repository named `flipperdevices/flipperzero-android` was found. The firmware this repository forks is GPL-3.0.
- The protocol definitions in `assets/protobuf` come from [flipperdevices/flipperzero-protobuf](https://github.com/flipperdevices/flipperzero-protobuf), which has no licence file. Their terms are unclear.

**Recommendation: build a new app, not a fork, and release it under GPL-3.0 to match this repository.**

| Reason | Detail |
| --- | --- |
| Scope | The official app is a large multi-module product with a hub, an app catalogue, an archive, firmware download, and remote services. This spec needs about nine screens and no network. Removing features from a fork is more work, and harder to audit, than building the small thing. |
| Privacy proof | "No network permission" is easy to show in a new app and hard to show in a fork with network code throughout. |
| Identity | A fork inherits Flipper branding and trademarks that KineticOS may not use. The app is named Kinetic and describes itself as "for Flipper Zero". |
| Upkeep | A fork must follow upstream's architecture and release pace. The RPC it speaks changes slowly; the last addition is version 0.25. |
| Reuse stays open | If the MIT licence is confirmed at the commit used, specific pieces such as the serial transport's flow control may be adapted with their copyright notice kept. MIT code can be combined into a GPL-3.0 app. Record each borrowed file and its commit, as [Port-Candidates.md](Port-Candidates.md) does for apps. |
| Protocol files | Until the protobuf repository's terms are clear, either ask Flipper Devices to add a licence or write the app's own schema from the documented message numbers and fields. Do not copy the `.proto` files into the app repository on an assumption. |

GPL-3.0 for the app keeps file-format parsers and test fixtures shareable with the firmware in both directions. This is a recommendation, not legal advice. The owner should confirm it before the first public release.

## Kinetic design language on the phone

The phone app should look like the device grew a larger screen. It reuses the UI Kit's rules and changes only what a colour touch screen requires.

| UI Kit rule | On the phone |
| --- | --- |
| One task and one primary action per screen | Same. One filled button per screen, at the bottom. Secondary actions are plain text below or beside it. |
| Single column | Same. No side-by-side panes, no cards in a grid, except the two-column remote tiles the device also uses. |
| Left-aligned title with a 1 px rule | Title at the top left with a hairline rule under it. No centred app bar, no large collapsing header. Home shows the small "Kinetic" label in the same place. |
| Square corners for status, rounded for controls | Chips are square and never tappable. Rows, buttons, and tiles are rounded. Shape still tells the user what can be pressed. |
| Filled chip for active, outlined for neutral | Same. The filled chip uses the accent with dark text. At most three chips per screen. A label and value join with a spaced middle dot. |
| Footer keeps each action in one place | The bottom zone holds the primary action on every screen. Back is the system gesture and is never drawn as a second control. |
| Short noun labels, sentence case | Same. Buttons name the result: Ring, Back up now, Install. |
| No mascot, no large wordmark | Same. No dolphin, no illustration, no onboarding carousel. |

**Colour.** Dark first. The background is true black so OLED pixels are off. Text is off-white. One accent, the pink already used for the state chip on the preview page (`#f4bfd0`), marks the active chip and the primary button. Red is reserved for destructive confirmation. A light theme follows the system setting and inverts to black on white, like the LCD.

**Type.** The system font for everything, so the user's font size setting applies. Titles are one size, body one size, and a fixed-width face is used only for UIDs and codes. The mirrored device screen is drawn pixel-exact at a whole-number scale and never smoothed.

**Spacing.** Four steps, as on the device: 4, 8, 16, and 24 dp. The screen margin is 16 dp. Rows are 56 dp tall.

**Layout and reach.** Portrait only in the MVP. The top third is for reading: title, chips, status text. The bottom third is for acting: the primary button, then the secondary. Lists start under the header and scroll under the thumb. Nothing a user must tap sits in the top corners. Destructive actions sit at the bottom right in outline style and always ask once.

**Motion.** Restrained. Screens change with a short fade or slide of about 150 to 200 ms. Nothing bounces, pulses for attention, or loops. Progress is a determinate bar whenever the byte count is known. Signal bars change in steps. A light haptic tick confirms Ring, Sent, and a finished transfer. The system "remove animations" setting turns all of it off.

**Words.** Errors say what happened and what to do next in one or two sentences. The app never shows a raw status code alone.

### Accessibility targets

| Target | Measure |
| --- | --- |
| Text contrast | At least 4.5:1, and 7:1 for body text on the dark theme |
| Control and chip-frame contrast | At least 3:1 against the background |
| Touch targets | At least 48 × 48 dp with 8 dp between them |
| Text scaling | Every screen usable at 200 % font size with no clipped or overlapping text; rows grow taller |
| Screen reader | Every control has a label and role. Chips are read as status text. Signal strength is read as a word. Progress announces at sensible intervals. |
| Colour independence | No state is shown by colour alone. Filled and outlined chips also differ in wording. |
| Motion | Honours the system reduced-motion setting |
| One-handed use | Every primary action reachable in the lower 40 % of a 6.7-inch screen |
| Standard | WCAG 2.2 level AA |

Known gap: the mirrored device screen is a bitmap and cannot be read by a screen reader. The direction pad is fully labelled, and Remotes and Files give labelled routes to the common tasks.

## Phasing

### MVP

Connect, Home and device status with clock sync, Find (ring, signal, last connected), Files, and Backup with restore.

| Acceptance criterion |
| --- |
| A new user goes from first launch to a connected Home screen in under two minutes, granting one permission and typing only the six-digit code. |
| Reopening the app within range reaches a connected Home screen with no taps. |
| Home shows battery, firmware version, and microSD free space that match the device's own screens. |
| After connecting, the device clock is within two seconds of the phone's. |
| Ring makes the device sound within two seconds of the tap. Signal updates at least once a second and reads Out of range within ten seconds of the device being switched off. |
| Rename, delete, import, and export work in each named folder. An imported file's checksum matches the device's. A transfer interrupted by walking away leaves no partial file under the final name. |
| A backup restored to a wiped spare microSD yields files with matching checksums, and restored settings take effect after the restart. |
| The Security key folder cannot be modified from Files, and its backup switch is off by default. |
| The installed app declares no network permission, and its data is excluded from Android's cloud backup. |
| Every screen meets the accessibility table. |
| The app has been run against a real device on KineticOS and on stock 1.5.1, not only against the emulator. |

### v1.1

Remotes on the phone, Screen, Update from a local package, Report a problem, and the owner contact poster editor once the firmware poster exists.

| Acceptance criterion |
| --- |
| A button tapped in Remotes is transmitted within one second, and the device returns to the launcher when the phone leaves the feature. |
| Screen shows portrait and landscape views the right way up. Short, long, and repeat presses behave as they do on the device. |
| An update from a local package finishes with the new version shown on Home. Each failure code produces its own sentence. A package for the wrong target is refused before upload. |
| An interrupted upload can be restarted and never triggers an install. |
| A report file contains only the fields shown in its preview. |
| Contact text saved on the phone appears on the device's poster and scans with a stock phone camera. |
| The app still declares no network permission. |

### Later

Kinetic Pair and the rotating beacon with background presence, Apps library browsing, optional firmware download, RPC over USB for fast transfers, a format-aware file editor, phone-triggered emulation, and a tablet or landscape layout.

| Acceptance criterion |
| --- |
| Each item has its own spec and passes the privacy rules below before it is scheduled. |
| Any feature that needs the network ships as a named switch that is off by default, and the app remains fully usable with it off. |
| Background presence is released only with measured battery figures for the phone and the Flipper. |

## Privacy

The app is local only by default. The MVP and v1.1 can show this directly: the app does not request Android's internet permission, so it has no way to send anything anywhere.

| Topic | Rule |
| --- | --- |
| Network | No internet permission in the MVP or v1.1. No account, no sign-in, no analytics, no crash upload, no remote configuration, no advertising identifier. |
| Permissions | Nearby devices only, declared as not used for location. Notifications are optional and only for transfer progress. Camera is requested later, only for scanning a Kinetic Pair code, at the moment of use. Location is never requested. |
| Stored on the phone | The bond, the device's name, the last-connected time, the last backup time, and the user's settings. No location and no history of signal readings. |
| Android cloud backup | The app's data is excluded from the phone's automatic cloud backup and device-to-device transfer, so the bond and any cached file names do not reach Google Drive. |
| Backups | Written only to the place the user picks. The app keeps no copy. A passphrase is offered every time. |
| Leaving the phone | Only by the user's explicit action through the share sheet or the file picker: a shared file, a backup archive, a screenshot, or a report. Each one is previewed first. |
| On the device | The app writes only what the user asked for: files, the clock, and later the contact text and the pairing key. |

What never leaves the phone on the app's own initiative:

- The contents and names of saved cards, tags, remotes, Sub-GHz captures, iButton keys, and scripts.
- U2F files and counters.
- The Flipper's name, serial details, hardware identifiers, and Bluetooth address.
- Signal readings and the last-connected time.
- The owner's contact text, which goes only to the owner's own Flipper.
- The pairing bond and, later, the beacon identity key.
- Device status, firmware version, and anything in a problem report.

Two cautions belong in the app's own wording. A backup archive holds access credentials and should be treated like a set of keys. A Flipper that is bonded to the phone trusts that phone, so Forget this device is offered on the Device screen and should be used before selling either one.

## Open questions

These need an answer from hardware or from the owner before the phase that depends on them.

| Question | Blocks |
| --- | --- |
| Does the RPC unlock request bypass a set PIN, and should a bonded phone be allowed to unlock at all? | Any unlock feature |
| How long do a full backup and an update upload take over Bluetooth LE on real hardware? The estimates in the wireframes are placeholders. | Backup wording, Update |
| Which battery level does the updater itself require? The app should match it, not invent one. | Update |
| Does Ring remain audible enough to locate the device in a bag? The piezo is small. | Find wording |
| What are the terms for the protobuf definitions? | First public release |
| Is the official app's MIT licence confirmed at the commit any code is borrowed from? | Any reuse |
| Where does the contact poster store its text, and in what format? | Poster editor |
| Should the app be published on an app store, as a signed download, or both? This affects update delivery, not this spec. | Release |
