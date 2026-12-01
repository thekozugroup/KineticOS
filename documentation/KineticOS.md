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

- On boot and after unlocking, show Read NFC, Read RFID, Remotes, 2FA Key, and Advanced. Back opens the portrait saver.
- Selecting a reader starts detection and shows the tag technology. Advanced provides the stock reader workflows.
- Remotes lets you pick a saved remote or a universal device category. Pick a button and press OK to send. The existing IR file format and factory presets are preserved. Fans uses the consumer IR database imported from Unleashed. [Pinned Unleashed preset data](https://github.com/DarkFlippers/unleashed-firmware/blob/9c6327764c18fc8376b5941aa8bde79fe681fe8f/applications/main/infrared/resources/infrared/assets/fans.ir)
- 2FA Key opens the stock USB U2F security key with connection and approval states. Press OK for each host request. Services must support U2F. Existing registrations depend on the original device and its U2F files. [Flipper U2F documentation](https://docs.flipper.net/zero/u2f)
- For a third-party portrait port, start with an app you use. Keep its data files and workflow, adapt its views and button mapping, and test return paths and long labels at 64 × 128. Rebuild against SDK 88.2 when imports differ. [Flipper app packaging](https://developer.flipper.net/flipperzero/doxygen/apps_on_sd_card.html)

The interface follows the Apple HIG principles of clear labels, visible feedback, and understandable navigation. Start common tasks from the launcher. Use one prompt to explain the current state, keep Back in a predictable position, and show the selected IR function before sending. [Apple Human Interface Guidelines](https://developer.apple.com/design/human-interface-guidelines/design-principles/)

## Rust

Keep the C firmware and try Rust in a small external app, such as a read-only inspector for exported remote files. The community bindings support this firmware's SDK 88.2 on `no_std` Cortex-M. Safe Rust helps control bounds and ownership in the parser. Calls into C drivers still depend on the correctness of the wrappers and drivers. Measure app size, peak RAM, and parse time against the same input files before deciding whether to use Rust more widely. [Flipper Zero Rust bindings](https://github.com/flipperzero-rs/flipperzero-rs#sdk-version)

## First hardware trial

Keep the emulator as the first check for every change. After approval for hardware testing, back up the existing microSD and settings, use a spare card for the trial, and keep the current firmware package for rollback. Check screen legibility and buttons in hand, tag reads, and an owned IR appliance. The emulator can verify firmware behavior and simulated inputs. Screen readability in ambient light and real radio or IR range require the device.
