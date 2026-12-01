# KineticOS development plan

KineticOS forks [Flipper Zero firmware 1.5.1](https://github.com/flipperdevices/flipperzero-firmware/releases/tag/1.5.1). It keeps the published SDK 88.2 symbol table and the official radio transmit policy. The first release changes the desktop and frequently used workflows. Advanced opens a portrait list of direct routes to the stock tools. Settings opens the full stock menu. Apps opens the microSD app browser.

## Firmware base

| Project | Role in KineticOS |
| --- | --- |
| Official firmware | Keep one upstream for SDK, drivers, built-in tools, and updates. |
| Momentum | Use its desktop and menu customization as a design reference. Its maintainers already incorporate much of Unleashed, so joining the complete forks would duplicate work. [Momentum project](https://github.com/Next-Flip/Momentum-Firmware) |
| Unleashed | Review individual patches when a specific supported workflow needs one. Check source licensing, dependencies, SDK impact, and emulator behavior before importing it. [Unleashed project](https://github.com/DarkFlippers/unleashed-firmware) |

## Portrait views and theming

Momentum's Vertical style turns its main menu upright, including the list and navigation. Momentum's asset packs supply animations, icons, and fonts. The menu style and selected pack live in firmware settings, and the app order is saved separately. App views still need to be laid out for 64 × 128. KineticOS uses the stock per-view orientation API for each port and ships its theme and priority workflow defaults with the firmware. Momentum's separate launcher order and built-in fallback for missing theme assets are useful patterns for future settings. [Momentum Vertical menu source](https://github.com/Next-Flip/Momentum-Firmware/blob/e1784e7418d8b074e971983ceb6fef0f37e52ae4/applications/services/gui/modules/menu.c#L277-L315) · [Momentum asset packs](https://github.com/Next-Flip/Momentum-Firmware/wiki/Graphics#asset-pack)

Port the full NFC reader, full RFID reader, and IR learning and editing when those workflows need the same portrait treatment. Reuse the existing workers, saved-file formats, and app APIs. Check input, long names, errors, and Back behavior on the 64 × 128 display. Keep each existing app accessible in its own orientation through Advanced while its portrait views are being developed.

## Everyday workflows

On boot and after unlocking, the device shows Read NFC, Read RFID, Remotes, 2FA Key, and Advanced. Back opens the portrait saver.

The saver and lock screen show only the time and the KineticOS wordmark. Unlock still uses Back three times, or the stock PIN when one is set, and the hint appears briefly after a key press. **Settings › Desktop › Lock Screen** controls the lock screen (`lock_screen_enabled` in `/int/.desktop.settings`, version 12, on by default; older files migrate with it on). When it is off, the device boots straight to the launcher without a PIN prompt, auto-lock and the lock menu are disabled, and Back stays on the launcher.

| Intent | First step | Feedback and next action |
| --- | --- | --- |
| Identify a tag | Open Read NFC or Read RFID. The reader is ready immediately. | Show the detected technology. Use retry for another tag or Back to leave. Advanced opens the full readers. |
| Control an appliance | Open Remotes and choose a saved remote or device type. | Name the focused button. OK sends the command. A universal search uses the stock progress view. |
| Approve a sign-in | Open 2FA Key and connect a USB host. | Wait for a named registration or sign-in prompt. A check confirms that request, and Cancel leaves the flow. |
| Find a full tool | Open Advanced and choose a tool by name. | Back returns to the menu. A tool's existing views stay available as its portrait version is developed. |

The centered icon shows what OK does. Back or Cancel sits at the right. A right arrow opens the selected item, a check confirms, and circular arrows repeat a scan. Keep text for the result, the focused remote command, and gestures such as holding a button or pressing Back three times. Use the same positions and meanings in each flow. [Apple HIG on buttons](https://developer.apple.com/design/human-interface-guidelines/buttons) · [Apple HIG on icons](https://developer.apple.com/design/human-interface-guidelines/icons)

The existing IR file format and factory presets are preserved. Fans uses the consumer IR database imported from Unleashed. [Pinned Unleashed preset data](https://github.com/DarkFlippers/unleashed-firmware/blob/9c6327764c18fc8376b5941aa8bde79fe681fe8f/applications/main/infrared/resources/infrared/assets/fans.ir)

The security key supports services accepting USB U2F. Existing registrations depend on the original device and its U2F files. [Flipper U2F documentation](https://docs.flipper.net/zero/u2f)

Rebuild third-party apps against SDK 88.2 when their imports differ. [Flipper app packaging](https://developer.flipper.net/flipperzero/doxygen/apps_on_sd_card.html)

Apps also lists BLE Beacon (`applications_user/blebeacon`, under Bluetooth). It advertises this device's own name, defaults to a 250 ms interval, and turns itself off after 5 minutes. SDK 88.2 has no scan call, so its Scan screen says so.

## Rust

Keep the C firmware and try Rust in a small external app, such as a read-only inspector for exported remote files. The community bindings support this firmware's SDK 88.2 on `no_std` Cortex-M. Safe Rust helps control bounds and ownership in the parser. Calls into C drivers still depend on the correctness of the wrappers and drivers. Measure app size, peak RAM, and parse time against the same input files before deciding whether to use Rust more widely. [Flipper Zero Rust bindings](https://github.com/flipperzero-rs/flipperzero-rs#sdk-version)

## First hardware trial

Keep the emulator as the first check for every change. After approval for hardware testing, back up the existing microSD and settings, use a spare card for the trial, and keep the current firmware package for rollback. Check screen legibility and buttons in hand, tag reads, and an owned IR appliance. The emulator can verify firmware behavior and simulated inputs. Screen readability in ambient light and real radio or IR range require the device.
