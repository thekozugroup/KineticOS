# KineticOS preview

Open [the interactive preview](index.html) in a browser. It runs offline. Use the on-screen D-pad or use the arrow keys, Enter, and Esc or Backspace. The preview uses demo tags, remote commands, and USB requests.

Press Back three times to unlock. Hold Up from the launcher or saver for the lock menu. Back from the launcher opens the saver, and OK returns to the launcher. **Try demo PIN** shows the stock PIN flow in the browser.

| Launcher | What opens |
| --- | --- |
| Read NFC | Portrait NFC technology reader |
| Read RFID | Portrait 125 kHz RFID reader |
| Remotes | Saved remotes and universal presets for TVs, audio, projectors, A/C, and fans |
| 2FA Key | Portrait USB U2F security key |
| Advanced | Direct entries for full NFC, RFID, Infrared, Sub-GHz, iButton, GPIO, Apps, and Settings via the full menu |

Remotes uses two columns of 24 × 22 controls, with rounded frames and proportions based on stock portrait panels. The saved picker opens folders in portrait. The focused command's name is shown below it, and long saved names scroll. Press OK to transmit. On a universal preset, OK starts the stock search. OK pauses the search, and Back stops it while running.

The center footer icon shows what OK does. The right icon shows Back or Cancel.

2FA Key uses the stock USB U2F application. Press OK once the host asks to register or sign in. It supports services that accept U2F as a second factor. The emulator uses test keys, so its registration signature cannot validate against the real device's attestation certificate. [Flipper U2F documentation](https://docs.flipper.net/zero/u2f)

The launcher heading is a small left-aligned Kinetic in the title font with a rule under it. The lock screen and saver show the time centered and a small left-aligned Kinetic under it, and nothing else. On the lock screen, `Back x3` appears briefly after a key press. Every title is left-aligned at x = 4, and the rule under it runs from x = 4 to x = 59. Footer icons keep their center and right slots.

Launcher rows are text only and use the firmware's `launcher_items` labels. Advanced rows pair a 12 px pixel icon with a short label, and Advanced scrolls six rows at a time. Status chips follow the [UI Kit](../../documentation/UI-Kit.md): square corners, 8 px side padding, and 4 px gaps. The preview draws all LCD text with a 5 × 7 stand-in for the stock fonts. [Pixelarticons source](https://github.com/halfmage/pixelarticons/commit/c9ecc2da61afde85dbe539025e3d931c6152ad75)

The lost-item finder is named Find My Device. Its app ID and source folder stay `findmyflipper`. The preview has no Find My Device screens yet.

## Native firmware emulator

This Mac has [FlipperZeroEmu v0.1.0](https://github.com/KaraZajac/FlipperZeroEmu) installed in the local development cache. Run these commands from the KineticOS checkout.

```sh
tool_cache="$HOME/Library/Caches/AI-Development/KineticOS"
emu="$tool_cache/emu-v0.1.0/flipperemu"
export PATH="$tool_cache/fbt-1.5.1/toolchain/current/bin:/opt/homebrew/sbin:$PATH"
"$emu" -d demo run --headless --detach --audio none -f "$PWD/dist/kineticos-f7-update.tgz"
"$emu" -d demo wait --timeout 20
"$emu" -d demo shot --text
"$emu" -d demo stop
```

The emulator expects the physical Flipper buttons. In the upright view, emulator Left moves up, Right moves down, Up moves right, and Down moves left. Stock tools and third-party apps retain their own orientation. The emulator's named demo device and virtual microSD live in `$tool_cache/emu-v0.1.0/devices/demo`.

To save a capture, run `python3 tools/kineticos-preview/native/capture.py OUT.png --device demo`. It reads the exact frame buffer from `shot --text` and writes an upright 64 × 128 1-bit PNG, black on white; add `--landscape` for stock 128 × 64 screens such as Desktop settings.

The browser gallery includes actual 64 × 128 firmware captures. Run the state checks with `node tools/kineticos-preview/self-test.cjs`. See the [firmware and app porting plan](../../documentation/KineticOS.md).

## Verification

The local firmware tag is `kineticos-0.1.0` at commit `e9193090`. The final package is built on Flipper firmware 1.5.1, with the original SDK 88.2 symbol table and the official radio transmit policy.

QEMU tested the launcher, reading and retrying virtual NFC and RFID tags, saved remote folders, all five preset screens, deliberate IR sending, and USB U2F user presence, test sign-in, and cancellation. Both PIN and non-PIN unlock returned straight to the launcher during development. Metronome 1.4 and Pomodoro Timer 1.5 ran against SDK 88.2. The offline Chrome preview and Node state tests cover the same navigation.

The SHA-256 of the update archive is `bd48ea401dc9d5697f0aa845289434a0d7b8e8105170f7596ca6542cc9bb7979`. Physical Flipper and microSD testing awaits approval.
