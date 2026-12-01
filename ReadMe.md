# KineticOS

A custom Flipper Zero firmware focused on intuitive operation, a clean UI, and refined everyday UX. KineticOS is a fork of [official Flipper Zero firmware 1.5.1](https://github.com/flipperdevices/flipperzero-firmware) and keeps the published SDK 88.2 symbol table and the official radio transmit policy. It borrows desktop and menu customization ideas from [Momentum](https://github.com/Next-Flip/Momentum-Firmware) and selected workflows from [Unleashed](https://github.com/DarkFlippers/unleashed-firmware).

## What makes it different

- **Portrait-first.** The launcher, readers, remotes and 2FA key are laid out for 64 × 128. Tools you use daily are one button press from boot.
- **Kinetic UI Kit.** Every screen follows set rules — spacing, chips, pixel icons, left-aligned titles, fixed footer actions — documented in [documentation/UI-Kit.md](documentation/UI-Kit.md).
- **No mascot.** The lock screen and saver show the time and a small Kinetic label, nothing else. Lock screen can be disabled entirely in Settings › Desktop › Lock Screen.
- **Plain language.** Actions are described by what they do, not by protocol jargon.
- **Apps.** First-party apps in `applications_user/` and a community port plan in [documentation/Port-Candidates.md](documentation/Port-Candidates.md) and [documentation/Apps-Library.md](documentation/Apps-Library.md).

## Everyday flows

On boot: **Read NFC · Read RFID · Remotes · 2FA Key · Advanced**. The center footer icon always shows what OK does; Back sits at the right. See [documentation/KineticOS.md](documentation/KineticOS.md) for intent maps and the full design rationale, and [tools/kineticos-preview/index.html](tools/kineticos-preview/index.html) for an offline interactive preview with real firmware captures.

## Building

```sh
./fbt updater_package
```

The update package lands in `dist/`. Full build notes in [documentation/KineticOS.md](documentation/KineticOS.md).

## Credits

Built on [Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware) by Flipper Devices Inc. (GPL-3.0). Pixel icons from [Pixelarticons](https://github.com/halfmage/pixelarticons) (MIT). Design references: Apple Human Interface Guidelines, the Essential Project Gem UI, Momentum's vertical menu, and Unleashed community presets.
