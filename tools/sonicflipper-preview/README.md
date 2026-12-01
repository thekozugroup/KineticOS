# KineticOS browser preview

Open `index.html` directly in a browser. The simulator works offline and loads no external assets. Use the on-screen D-pad or the arrow keys, Enter, and Esc or Backspace.

Press Back three times to unlock without a PIN. Flipper 1.5.1 allows up to 600 ms between Back events. **Try demo PIN** starts a separate example with a fixed directional PIN. From the app list, Back opens the screensaver and OK returns to the list. Hold Up to open the lock menu.

| App list | Native destination | Argument or action |
| --- | --- | --- |
| Read NFC | NFC | `sonic-read` |
| Read RFID | 125 kHz RFID | `sonic-read` |
| Remotes | Infrared | `sonic-remotes` |
| 2FA Key | U2F | Stock app |
| Advanced | Stock loader menu | `loader_show_menu()` |

**Present demo tag** simulates a tag arriving at the reader. The result shows the tag technology.

**Remotes** opens Saved, TVs, Audio, Projectors and A/C. Saved opens the fictional Desk TV remote. Use the four directional buttons to move through the two-column controls. Only the focused command shows its name. Long names scroll, and OK shows simulated send feedback.

**2FA Key** previews the stock USB U2F shortcut. Press OK to step through Connect USB, Key ready, Press OK and Approved. All four states are local to the simulator.

**Advanced** shows the stock loader layout sideways on the portrait canvas. Press or hold OK to open it.

The **Design mockups** are 64 × 128 screenshots of the browser simulator. The **Native firmware captures** were taken in QEMU. Open any image to see its original pixels. All radio examples use fictional data.

The reader and remote controls use verbatim Pixelarticons glyphs. [Pinned source](https://github.com/halfmage/pixelarticons/commit/c9ecc2da61afde85dbe539025e3d931c6152ad75) · [MIT license](assets/pixelarticons/LICENSE)

The preview wordmark is a 54 × 10 pixel bitmap from the Doto variable font at 10 px, weight 900 and roundness 0. The render uses a binary alpha mask and displays at 1:1 on the LCD. [Pinned Doto source](https://github.com/oliverlalan/Doto/tree/1c587f2eed62cb257055540ac2a15f356070414f) · [SIL Open Font License](assets/doto/OFL.txt)

Run the state self-test from the repository root with Node.js.

```sh
node tools/sonicflipper-preview/self-test.cjs
```

## Native firmware emulator on this Mac

The firmware package is `dist/sonicflipper-f7-update.tgz` in the local checkout. The emulator uses a virtual SD card. Start it from the repository root.

```sh
tool_cache="$HOME/Library/Caches/AI-Development/SonicFlipper"
emu="$tool_cache/emu-v0.1.0/flipperemu"
export PATH="$tool_cache/fbt-1.5.1/toolchain/current/bin:/opt/homebrew/sbin:$PATH"
"$emu" -d demo run --headless --detach --audio none -f "$PWD/dist/sonicflipper-f7-update.tgz"
"$emu" -d demo wait --timeout 20
"$emu" -d demo shot --text
"$emu" -d demo stop
```

The native emulator treats the keyboard directions as physical Flipper buttons. On portrait screens, Left moves up and Right moves down. OK selects the current item. Advanced opens the stock landscape menu.

The prototype uses official Flipper firmware 1.5.1 and SDK 88.2. Both PIN and non-PIN unlock returned directly to the launcher in QEMU. Metronome 1.4 and Pomodoro Timer 1.5 built against that API and ran on the final firmware. NFC and RFID were checked with synthetic tags. Infrared sent one virtual command after a separate OK press. These tests used the emulator's card and radios.
