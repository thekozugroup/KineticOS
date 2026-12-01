# SonicFlipper browser preview

Open `index.html` directly in a browser. The simulator works offline and loads no external assets. Use the on-screen D-pad or the arrow keys, Enter, and Esc or Backspace.

Press Back three times to unlock without a PIN. Flipper 1.5.1 allows up to 600 ms between Back events. **Try demo PIN** starts a separate example with a fixed directional PIN. Hold Up from the app list to lock.

| App list | Native destination | Argument or action |
| --- | --- | --- |
| Read NFC | NFC | `sonic-read` |
| Read RFID | 125 kHz RFID | `sonic-read` |
| Remotes | Infrared | `sonic-remotes` |
| Advanced | Stock loader menu | `loader_show_menu()` |

**Present demo tag** simulates a tag arriving at the reader. In **Remotes**, open **Desk TV** and press OK on a saved command to see simulated send feedback. Advanced shows the stock loader layout sideways on the portrait canvas and previews its standard app entry.

The **Screen previews** section collects the original 64 × 128 PNGs. Open any image to see the native-size file. All radio examples use fictional data.

Run the state self-test from the repository root with Node.js.

```sh
node tools/sonicflipper-preview/self-test.cjs
```
