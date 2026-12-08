# KineticOS port candidates

These apps are candidates for a 64 × 128 portrait port that follows the [UI Kit](UI-Kit.md). Each one must be rebuilt against SDK 88.2 and keep the official radio transmit policy. See the [development plan](KineticOS.md) for the firmware base.

Effort is the work needed for the portrait layout only:

- **Easy**: one custom canvas view or a short list.
- **Medium**: several scenes built on stock modules, or a custom view that needs a new layout.
- **Hard**: wide charts or tables, long forms, or text entry. The stock text keyboard is drawn for 128 px, so text entry stays landscape until KineticOS has a portrait keyboard.

Licenses were read from each repository's GitHub metadata on 2026-12-01. Confirm the license in the app's own folder at the commit you import.

## Sources

| Source | Repository | License |
| --- | --- | --- |
| Official extra apps | https://github.com/flipperdevices/flipperzero-good-faps | GPL-3.0 |
| Unleashed app pack | https://github.com/xMasterX/all-the-plugins | GPL-3.0 |
| Momentum app pack | https://github.com/Next-Flip/Momentum-Apps | No repository license. Each app carries its own. |

## NFC, RFID, Sub-GHz, and iButton

| App | Source | License | What it does | Effort | Notes |
| --- | --- | --- | --- | --- | --- |
| NFC Magic | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/nfc_magic | GPL-3.0 | Checks and writes Gen1, Gen2, and Gen4 magic cards. | Medium | Scenes use stock submenus and popups. The Gen4 password entry needs the keyboard. |
| MFKey | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/mfkey | GPL-3.0 | Recovers MIFARE Classic keys from nonces collected by the stock NFC app. | Easy | One progress view. It uses a lot of RAM, so measure it on SDK 88.2. |
| NFC/RFID Detector | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/nfc_rfid_detector | GPL-3.0 | Shows whether a reader's field is 13.56 MHz or 125 kHz. | Easy | One view. It suits a filled status chip for each field. |
| PicoPass | https://github.com/bettse/picopass | Not declared in metadata | Reads, saves, and writes iCLASS and PicoPass cards. | Medium | Many scenes on stock modules. Confirm the license with the author. |
| T5577 Multiwriter | https://github.com/Leptopt1los/t5577_multiwriter | Not declared in metadata | Writes several 125 kHz credentials to one T5577 tag. | Medium | File picker and list scenes. Confirm the license with the author. |
| Weather Station | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/weather_station | GPL-3.0 | Receives and decodes Sub-GHz weather sensors. Receive only. | Hard | The receiver list and detail view are laid out for 128 px. |
| POCSAG Pager | https://github.com/xMasterX/all-the-plugins/tree/dev/base_pack/pocsag_pager | GPL-3.0 | Receives and decodes POCSAG pager messages. Receive only. | Hard | Long messages need wrapping at about ten characters per line. |
| Spectrum Analyzer | https://github.com/xMasterX/all-the-plugins/tree/dev/base_pack/spectrum_analyzer | GPL-3.0 | Plots Sub-GHz signal strength across a band. Receive only. | Hard | The chart needs width. A portrait version could plot frequency on the long axis. |
| ProtoView | https://github.com/antirez/protoview | BSD-2-Clause | Shows and decodes raw Sub-GHz pulses. | Hard | The waveform view assumes 128 px. Port the receive and decode views and leave out the transmit builder. |
| iButton Converter | https://github.com/xMasterX/all-the-plugins/tree/dev/base_pack/ibutton_converter | GPL-3.0 | Converts Cyfral and Metakom keys to the Dallas format. | Medium | File picker plus a result screen. |
| Dallas Tester | https://github.com/xMasterX/all-the-plugins/tree/dev/base_pack/flipper-dallas-tester | GPL-3.0 | Reads a Dallas iButton and shows its ID and checksum. | Easy | One result view that maps to the KineticOS reader layout. |

## Time and everyday tools

| App | Source | License | What it does | Effort | Notes |
| --- | --- | --- | --- | --- | --- |
| Clock | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/clock | GPL-3.0 | Shows the time and date, with a stopwatch. | Easy | One canvas. It can share the saver's time layout. |
| Nightstand Clock | https://github.com/Next-Flip/Momentum-Apps/tree/dev/nightstand_clock | Per app | Shows a large clock with backlight control. | Easy | One canvas. |
| Metronome | https://github.com/panki27/Metronome | Not declared in metadata | Beats time with sound, vibration, and a visual beat. | Easy | Version 1.4 already runs on SDK 88.2. Ask the author for a license before bundling it. |
| Pomodoro Timer | https://github.com/Th3Un1q3/flipp_pomodoro | Custom `LICENSE.md` | Runs focus and break timers. | Easy | Version 1.5 already runs on SDK 88.2. Read the license file before bundling it. |
| Countdown Timer | https://github.com/Next-Flip/Momentum-Apps/tree/dev/cntdown_timer | Per app | Counts down from a set time and sounds an alarm. | Easy | One canvas with a time picker. |
| Multi Converter | https://github.com/theisolinearchip/flipperzero_stuff/tree/main/applications/multi_converter | Unlicense | Converts between number bases and common units. | Medium | The two-value view and the unit picker need a stacked layout. |
| Calculator | https://github.com/Next-Flip/Momentum-Apps/tree/dev/calculator | Per app | Basic calculator with an on-screen keypad. | Medium | A four-column keypad fits 64 px with 14 px keys. |
| Authenticator | https://github.com/akopachov/flipper-zero_authenticator | GPL-3.0 | Generates TOTP and HOTP codes. | Hard | Token setup needs text entry. The code view alone is easy. |
| QR Code | https://github.com/bmatcuk/flipperzero-qrcode | MIT | Displays QR codes from files on the microSD card. | Easy | A square code fits the 64 px width up to version 11 at 1 px per module. |

## Notes and files

| App | Source | License | What it does | Effort | Notes |
| --- | --- | --- | --- | --- | --- |
| Text Viewer | https://github.com/xMasterX/all-the-plugins/tree/dev/base_pack/text_viewer | GPL-3.0 | Opens text files from the microSD card. | Medium | Portrait shows more lines of fewer characters, so add word wrap. Use it as the read-only notes app. |
| Tasks | https://github.com/Next-Flip/Momentum-Apps/tree/dev/tasks | Per app | Keeps a checklist on the microSD card. | Hard | Adding a task needs text entry. The checklist itself is a standard row list. |
| Hex Viewer | https://github.com/QtRoS/flipper-zero-hex-viewer | MIT | Shows a file's bytes and text. | Medium | Portrait fits four bytes per row with the offset on its own line. |

## GPIO

| App | Source | License | What it does | Effort | Notes |
| --- | --- | --- | --- | --- | --- |
| Signal Generator | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/signal_generator | GPL-3.0 | Outputs PWM and clock signals on GPIO pins. | Medium | Uses the stock variable item list, which needs a portrait row style. |
| i2c Tools | https://github.com/NaejEL/flipperzero-i2ctools | GPL-3.0 | Scans, sniffs, and sends on an I2C bus. | Medium | The scanner maps to a row list. The sniffer view needs a new layout. |
| Unitemp | https://github.com/quen0n/unitemp-flipperzero | GPL-3.0 | Reads temperature, humidity, and pressure sensors. | Hard | Many scenes and a sensor carousel. Port the reading view first. |
| Servo Tester | https://github.com/mhasbini/ServoTesterApp | MIT | Drives a hobby servo with an adjustable pulse width. | Easy | One canvas with a value and a bar. |
| Flashlight | https://github.com/Next-Flip/Momentum-Apps/tree/dev/flashlight | Per app | Switches an LED on a GPIO pin. | Easy | One state. It suits a filled chip for On. |
| SPI Mem Manager | https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/spi_mem_manager | GPL-3.0 | Reads, writes, and erases SPI flash chips. | Medium | Scene-based, with progress views and a wiring diagram drawn for 128 px. |

## Excluded

Jammers, deauthentication tools, brute-force tools, fuzzers, and spam apps are out of scope. That excludes `subbrute`, `multi_fuzzer`, `esp8266_deauth`, `wifi_deauther`, `mousejacker`, and similar entries in the packs above. BLE Spam is handled as separate work and is not listed here: the clean-room port in `applications_user/ble_spam` floods Apple Continuity, Google Fast Pair, Samsung EasySetup, Windows Swift Pair, and LoveSpouse popups, and the packet builders are written from public protocol notes rather than copied from any upstream source.

## Suggested order

1. Clock, Metronome, and Pomodoro Timer, because each is one canvas and two of them already run.
2. NFC/RFID Detector, Dallas Tester, and Flashlight, to exercise chips and the reader layout.
3. Text Viewer and Multi Converter, to settle wrapping and stacked values.
4. NFC Magic and Signal Generator, which need portrait versions of the stock submenu and variable item list.
5. The hard group, after a portrait keyboard and a portrait chart pattern exist.
