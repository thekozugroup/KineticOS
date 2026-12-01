# Find My Flipper

This plan covers what a lost-item finder for Flipper Zero can honestly do under KineticOS, which keeps stock firmware 1.5.1, SDK 88.2, and the official radio stack. The app skeleton lives in `applications_user/findmyflipper`. Its radio layer is a stub: it sends no advertisements and performs no scans.

The short answer: Flipper cannot become a certified Apple Find My or Google Find Hub accessory. It can advertise one Bluetooth LE beacon, so an owner-paired rotating beacon is realistic. Scanning for other tags is not possible on the stock radio stack.

## How Apple's offline finding works

A lost Apple device or accessory broadcasts a rotating public key over Bluetooth LE. Any nearby Apple device acts as a finder: it encrypts its own location to that key and uploads the result. Only the owner holds the matching private key.

| Part | Detail |
| --- | --- |
| Identity | A P-224 key pair `{d, P}` and a 256-bit secret `SK0`, generated on the owner's device and synced only through end-to-end encrypted iCloud Keychain. |
| Rotation | `SKi = KDF(SKi-1, "update")`, `(ui, vi) = KDF(SKi, "diversify")`, `Pi = ui × P + vi × G`. The broadcast key changes about every 15 minutes. |
| Broadcast | P-224 was chosen because the public key fits in one Bluetooth payload. |
| Finder upload | The finder encrypts its location to `Pi`. Apple says it cannot tell who the finder is or whose device was found. |
| Owner lookup | The owner's devices recompute the recent `Pi` values, fetch matching reports, and decrypt them locally. |

Source for the table: [Apple Platform Security, Find My security](https://support.apple.com/guide/security/find-my-security-sec6cbc80fd0/web).

The byte layout comes from independent research, since Apple publishes the accessory specification only to MFi members. The TU Darmstadt paper reports a legacy advertisement carrying Apple's company ID with the key split between the random static address and the manufacturer data, and finder reports encrypted with ECIES and indexed by a hash of the advertised key. The same group's OpenHaystack project shows that a plain microcontroller can be located through the network by broadcasting a key the owner generated. OpenHaystack uses one fixed key, which its authors note makes the tag trackable by anyone nearby. It also needs a Mac, an Apple account, and a Mail plug-in to fetch reports. [Heinrich et al., "Who Can Find My Devices?", PoPETs 2021](https://doi.org/10.2478/popets-2021-0045) · [OpenHaystack](https://github.com/seemoo-lab/openhaystack)

### U1, the Secure Enclave, and certification

- **Ultra Wideband (U1 and U2 chips).** UWB is used for Precision Finding at close range. The crowd-sourced network runs on Bluetooth LE alone, so lacking UWB only rules out the direction arrow. [Apple Nearby Interaction](https://developer.apple.com/nearby-interaction/)
- **Key custody.** Owner keys never reach Apple and sync through iCloud Keychain. This plan found no Apple component named "Secure Companion"; the relevant pieces are the Secure Enclave and iCloud Keychain on the owner's devices.
- **Program access.** A third-party accessory joins through the MFi Program, which gates the specification. The owner's iPhone enrols the accessory, and Apple's servers take part in pairing. A hobby device cannot complete that flow. [Apple Find My network accessory program](https://developer.apple.com/find-my/)

## How Google's Find Hub network works

Google renamed the Find My Device network to Find Hub. The accessory specification is public and still lives at its `fmdn` address. It extends Fast Pair.

| Part | Detail |
| --- | --- |
| Identity | A 32-byte ephemeral identity key (EIK) chosen by the owner's phone and written over the Fast Pair Beacon Actions characteristic, encrypted with the 16-byte account key. |
| Rotation | The tag encrypts a time counter with AES-ECB-256 under the EIK, reduces it modulo the curve order, and advertises the x coordinate of `r × G`. The counter has its low 10 bits cleared, so the identifier changes every 1024 seconds. |
| Curves | SECP160R1 gives a 20-byte identifier that fits legacy advertising. SECP256R1 gives 32 bytes and needs Bluetooth 5 extended advertising. |
| Broadcast | Service data under UUID `0xFEAA`, frame type `0x40`, or `0x41` in unwanted tracking protection mode, at least once every 2 seconds and at 0 dBm or more. |
| Clock | The tag must save its clock at least daily and resync after power loss, because the owner resolves identifiers by time. |
| Provisioning | Fast Pair only. The model ID comes from Google's Nearby Device Console with the Find Hub capability enabled, and location tags need an approved device proposal. |
| Safety duties | Implement the cross-vendor unwanted tracker protocol, ring at 60 phon or more, offer a user-operated way to stop advertising, and publish disablement instructions. |

Source: [Google Find Hub Network accessory specification](https://developers.google.com/nearby/fast-pair/specifications/extensions/fmdn). The unwanted tracker protocol is developed at the [IETF DULT working group](https://datatracker.ietf.org/wg/dult/about/).

## What Flipper Zero can do

Checked against this repository:

| Capability | State on KineticOS | Evidence |
| --- | --- | --- |
| Send one extra legacy advertisement with a chosen address, interval, power, and 31 bytes of data | Available | `furi_hal_bt_extra_beacon_*` is exported in `targets/f7/api_symbols.csv`. See `applications/examples/example_ble_beacon`. |
| Scan for other devices' advertisements | Not available | `fbt_options.py` sets `COPRO_STACK_TYPE = "ble_light"`. The light coprocessor stack is peripheral-only, and the SDK has no observer API. |
| Bluetooth 5 extended advertising | Not available | The extra beacon is a legacy advertisement, so only Google's 20-byte identifier would fit. |
| Elliptic curve maths for rotation | Not exported | `mbedtls_ecp_mul` is marked `-` in the symbol table. An app must bundle its own P-224 or SECP160R1 code. |
| Ultra Wideband | No hardware | Precision Finding is impossible. |
| Advertising while switched off | Not possible | The STM32WB55 is unpowered when Flipper is off. Phones and AirTag-class tags keep a low-power beacon alive. |
| Loud ringer | Small piezo | Unlikely to meet Google's loudness requirement. Unmeasured. |

### Constraints that decide the scope

- **Enrolment.** Both networks require the owner's phone to enrol a certified accessory. Apple gates the specification behind MFi. Google requires a registered model ID and approval for location tags. KineticOS has neither.
- **Riding Apple's network unofficially.** The OpenHaystack approach works on Flipper's radio, and a community app called FindMyFlipper already does this with the extra beacon. [MatthewKuKanich/FindMyFlipper](https://github.com/MatthewKuKanich/FindMyFlipper) It depends on behaviour Apple has not approved and can change, needs separate tooling to fetch reports, and with a fixed key it makes the carrier trackable. KineticOS should not ship this as a default feature. The shared name also needs resolving before release.
- **Battery.** A beacon only helps while Flipper is on. Continuous advertising every 2 seconds keeps the radio core waking. The saver mode trades findability for runtime. Neither has been measured on hardware.
- **Background running.** The extra beacon keeps advertising after an app exits, but key rotation and duty cycling need a timer. An external app's timer stops when the app closes, so real rotation needs a firmware service.
- **Clock.** Rotation by time needs a clock both sides agree on. Flipper's clock is set by hand or by the mobile app and is lost if the battery fully drains.
- **Transmit policy.** KineticOS keeps the official radio policy. The beacon stays inside the stock extra-beacon API and its power levels.

## Proposed KineticOS scope

| Feature | Verdict | What it is |
| --- | --- | --- |
| (a) Beacon advertiser | Feasible on stock radio | A KineticOS-format rotating beacon derived from keys the owner's phone created at pairing. Modes: Off, On at a 2 second interval, and Saver at a 10 second burst every 10 minutes. |
| (b) Passive scanner | Blocked | Needs a coprocessor stack with the observer role and a firmware API for scan results. That changes the radio image KineticOS has committed to keeping. The UI exists with labelled sample rows only. |
| (c) Kinetic Pair | Feasible, unbuilt | Flipper shows a QR code. The phone app scans it, connects over the existing Bluetooth LE serial link, both sides confirm a 6-digit code, and the phone writes the identity key. |
| (d) Owner contact poster | Feasible now | A portrait screen with "If found" text and a QR code for a contact address the owner chose. It needs no radio and works with any phone camera. |

What (a) does not give: a location on a map from strangers' phones. Without Apple's or Google's network, only the owner's phone running Kinetic Pair, or another device the owner set up, can recognise the beacon. It answers "is my Flipper within Bluetooth range, and am I getting closer". The contact poster is the only feature that helps when a stranger finds the device.

### Beacon format sketch

Use manufacturer data in one legacy advertisement: a format byte, a truncated rotating identifier, and a battery flag. Use a random non-resolvable address that rotates with the identifier. Take the rotation period from Google's public design, 1024 seconds with a randomised offset, so the address and payload change together. Derive the identifier with HMAC-SHA-256 over the time counter; a symmetric construction is enough because only the owner needs to recognise it, and it avoids bundling elliptic curve code. This is a private format and gets no help from either network.

### Pairing sketch

1. Flipper generates a one-time pairing secret and shows it as a QR code together with its Bluetooth address.
2. The phone scans it, connects, and both sides derive a session key from the secret.
3. Both screens show a 6-digit code. The owner confirms on Flipper with OK.
4. The phone sends the identity key and current time. Flipper stores the key in its internal storage.

A version 2 QR code, 25 by 25 modules, draws at 2 pixels per module in 50 pixels and leaves a 7-pixel quiet zone on the 64-pixel screen. It holds 32 bytes at the lowest error correction level, which sets the size budget for step 1. SDK 88.2 has no QR encoder, so one must be added to the app.

### Safety

A beacon that rotates identifiers is not announced by Apple's or Google's unwanted tracker alerts, because it is in neither network. Keep it limited to the owner's own Flipper: no cloning of other tags' identifiers, no importing of arbitrary keys, and a visible status chip whenever the beacon is on.

## App skeleton

`applications_user/findmyflipper` builds as an external app against SDK 88.2 with `./fbt fap_findmyflipper`.

| Screen | Layout on 64 × 128 | State today |
| --- | --- | --- |
| Menu | Four rows: Beacon, Scanner, Pair, About | Works |
| Beacon | Status chip, Off / On / Saver rows, detail line | Selecting On or Saver shows `NO KEY`. Nothing is transmitted. |
| Scanner | Status chip, two-line rows with four-bar RSSI | Shows five built-in sample rows under a `DEMO` chip |
| Pair | QR area, then two instruction pages | Draws finder patterns marked "no QR". No code is generated. |
| About | Scrolling text | States that the radio is not wired up |

Every screen follows the footer rule from the UI kit: the OK action icon is centred and Back sits at the right. All radio access goes through `findmyflipper_hal.h`. Its TODO notes list the work for each feature. The screens have been compiled only; they have not been run in the emulator or on a device.

## Next steps

1. Build the contact poster with a vendored QR encoder. It is the only feature with value to a finder.
2. Specify the beacon format and Kinetic Pair protocol, then implement the beacon in the HAL on the extra-beacon API.
3. Measure battery drain for On and Saver on hardware after approval for device testing.
4. Decide separately whether a firmware beacon service and a scanning-capable radio stack are worth leaving the stock radio image.
