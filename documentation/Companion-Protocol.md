# Companion protocol: how an Android app talks to KineticOS

Research date: 2026-12-01. Scope: Flipper Zero firmware 1.5.1 as forked by KineticOS (`kineticos-0.1.0-5-ged6d4e2f`), read from this tree, plus the official Android app and protobuf repositories fetched from GitHub.

Every protocol claim below cites either a file and line in this tree or a pinned upstream URL. Anything not confirmed from one of those is marked **UNVERIFIED**.

## Summary

- The firmware has no Bluetooth Classic and no SPP profile. The only wireless transport is BLE, through a custom GATT "serial" service with flow control.
- There is no CLI over BLE. A BLE connection opens an RPC session directly. The CLI exists on USB CDC only, where the text command `start_rpc_session` switches the port to RPC.
- The wire format is a stream of `PB.Main` protobuf messages, each prefixed with a varint length. There is no magic number, checksum or other framing.
- The firmware has no "paired mobile app" state. Access control is entirely BLE bonding: every characteristic requires an authenticated link, and the RPC session only opens after pairing completes.
- The storage RPC has no quota. It has fixed size limits (512-byte chunks, 255-byte paths, 8 entries per listing message) and ASCII-only names.
- There is no screenshot RPC. The official app's screenshot is a PNG of the most recent streamed frame. The premise that the app "prefers screenshots over framebuffer streaming" is not supported by either codebase.
- KineticOS has not modified `applications/services/rpc`, `applications/services/bt`, `targets/f7/ble_glue` or `assets/protobuf`: the latest commits touching those paths are upstream ones (`git log -- <paths>`, newest `1be25b29`). The official app should therefore work unchanged; this was not tested on hardware (**UNVERIFIED**).

## Sources

In-tree paths are relative to the repository root.

Upstream sources, pinned:

| Tag | Repository and commit | Notes |
| --- | --- | --- |
| **[PB]** | `https://github.com/flipperdevices/flipperzero-protobuf/tree/1c84fa48919cbb71d1cc65236fc0ee36740e24c6` | Head of `dev` when fetched. Identical to the in-tree submodule `assets/protobuf` (`git submodule status` reports `1c84fa48… assets/protobuf (0.25)`), so `assets/protobuf/*.proto` line numbers apply to both. |
| **[APP]** | `https://github.com/flipperdevices/Flipper-Android-App/tree/fe6f0fe655aaf98b631653370e8ac66fcb03ea01` | Head of `dev`, committed 2026-11-25. The task brief named this repository `flipperzero-android`; the actual name is `Flipper-Android-App`. |

Files read from **[APP]** (append the path to `https://github.com/flipperdevices/Flipper-Android-App/blob/fe6f0fe655aaf98b631653370e8ac66fcb03ea01/`):

| Tag | Path |
| --- | --- |
| A1 | `components/bridge/connection/transportconfigbuilder/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/configbuilder/impl/builders/FlipperZeroBleBuilderConfig.kt` |
| A2 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/BleDeviceConnectionApiImpl.kt` |
| A3 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/utils/BleConstants.kt` |
| A4 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/serial/SerialApiFactory.kt` |
| A5 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/serial/FSerialUnsafeApiImpl.kt` |
| A6 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/serial/FSerialOverflowThrottler.kt` |
| A7 | `components/bridge/connection/transport/ble/impl/src/androidMain/kotlin/com/flipperdevices/bridge/connection/transport/ble/impl/serial/FSerialRestartApiImpl.kt` |
| A8 | `components/bridge/connection/pbutils/src/commonMain/kotlin/com/flipperdevices/bridge/connection/pbutils/ProtobufKtx.kt` |
| A9 | `components/bridge/connection/feature/rpc/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/rpc/reader/PeripheralResponseReader.kt` |
| A10 | `components/bridge/connection/feature/rpc/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/rpc/impl/FRpcFeatureApiImpl.kt` |
| A11 | `components/bridge/connection/feature/rpc/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/rpc/impl/FProtobufMessageCollector.kt` |
| A12 | `components/bridge/connection/feature/protocolversion/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/protocolversion/impl/api/FVersionFeatureApiImpl.kt` |
| A13 | `components/bridge/connection/pbutils/src/commonMain/kotlin/com/flipperdevices/bridge/connection/pbutils/ProtobufConstants.kt` |
| A14 | `components/bridge/connection/feature/storage/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/storage/impl/fm/upload/FFlipperSink.kt` |
| A15 | `components/bridge/connection/feature/storage/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/storage/impl/fm/upload/WriteRequestLooper.kt` |
| A16 | `components/bridge/connection/feature/storage/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/storage/impl/fm/download/ReaderRequestLooper.kt` |
| A17 | `components/bridge/connection/feature/storage/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/storage/impl/fm/upload/FFileUploadApiImpl.kt` |
| A18 | `components/bridge/connection/feature/storage/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/storage/impl/fm/delete/FFileDeleteApiImpl.kt` |
| A19 | `components/bridge/connection/feature/screenstreaming/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/screenstreaming/impl/api/FScreenStreamingFeatureApiImpl.kt` |
| A20 | `components/screenstreaming/impl/src/main/java/com/flipperdevices/screenstreaming/impl/viewmodel/repository/StreamingRepository.kt` |
| A21 | `components/screenstreaming/impl/src/main/java/com/flipperdevices/screenstreaming/impl/viewmodel/repository/ScreenStreamFrameDecoder.kt` |
| A22 | `components/screenstreaming/impl/src/main/java/com/flipperdevices/screenstreaming/impl/viewmodel/ScreenshotViewModel.kt` |
| A23 | `components/firstpair/impl/src/main/java/com/flipperdevices/firstpair/impl/viewmodels/connecting/FirstPairBleManager.kt` |
| A24 | `components/firstpair/connection/api/src/main/java/com/flipperdevices/bridge/api/utils/Constants.kt` |
| A25 | `components/bridge/connection/feature/screenstreaming/impl/src/commonMain/kotlin/com/flipperdevices/bridge/connection/feature/screenstreaming/impl/api/FScreenUnlockFeatureApiImpl.kt` |

Citations use the form `A6:L83-94` (tag, then line range in that file).

Not read, and therefore not a basis for any claim here: the app's USB transport implementation, its storage listing base class (`FlipperListingDelegate.kt`), the Nordic BLE library the app builds on, and any released APK. The `dev` branch may differ from the Play Store build.

## 1. Transport

### 1.1 No Bluetooth Classic, no SPP

- The radio coprocessor image is ST's BLE-only light stack: `COPRO_STACK_BIN = "stm32wb5x_BLE_Stack_light_fw.bin"`, `COPRO_STACK_TYPE = "ble_light"` (`fbt_options.py:30-32`).
- The BT service refuses to start a profile unless the stack is the BLE light or full stack (`targets/f7/furi_hal/furi_hal_bt.c:139-145`, `:181-184`).
- A case-insensitive search of `applications/`, `targets/`, `furi/` and `documentation/` for `rfcomm`, `serial port profile`, `BR/EDR` and `bluetooth classic` returns no matches.

There is no SPP UUID to document. An Android app must use the BLE GATT API (`BluetoothGatt`), not `BluetoothSocket`.

### 1.2 Sessions and their transports

`rpc_session_open()` is called from exactly three places outside tests:

| Owner | Opened by | Transport |
| --- | --- | --- |
| `RpcOwnerBle` | `applications/services/bt/bt_service/bt.c:273` | BLE serial profile |
| `RpcOwnerUsb` | `applications/services/rpc/rpc_cli.c:50` | USB CDC, after CLI command `start_rpc_session` (registered at `applications/services/rpc/rpc.c:441-447`) |
| `RpcOwnerUart` | `applications/services/expansion/expansion_worker.c:195` | Expansion module UART |

The owner enum is at `applications/services/rpc/rpc.h:34-40`. On USB the CLI command bridges the pipe into the session in 64-byte reads until the pipe closes or a `StopSession` arrives (`rpc_cli.c:16`, `:67-79`).

The Android app also has a USB transport config (`components/bridge/connection/transportconfigbuilder/impl/.../FlipperZeroUsbBuilderConfig.kt` in **[APP]**). How it enters RPC mode over USB was not read (**UNVERIFIED**).

### 1.3 BLE GATT services exposed by the serial profile

The default profile is `ble_profile_serial` (`bt.c:467-474`). It starts three services: Device Information, Battery and Serial (`targets/f7/ble_glue/profiles/serial_profile.c:27-29`).

**Serial service.** UUIDs are stored least-significant byte first in `targets/f7/ble_glue/services/serial_service_uuid.inc:2-12`. Reversed to canonical form they match the Android app's constants exactly (A1:L21-27):

| Role (firmware name) | Canonical UUID | Firmware source | Properties | App name |
| --- | --- | --- | --- | --- |
| Service | `8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000` | `serial_service_uuid.inc:2-3` | Primary | `serialServiceUuid` |
| TX (Flipper to phone) | `19ed82ae-ed21-4c9d-4145-228e61fe0000` | `serial_service_uuid.inc:5-6` | Read, Indicate (`serial_service.c:33-42`) | `rxServiceCharUuid` |
| RX (phone to Flipper) | `19ed82ae-ed21-4c9d-4145-228e62fe0000` | `serial_service_uuid.inc:7-8` | Read, Write, Write Without Response (`serial_service.c:23-32`) | `txServiceCharUuid` |
| Flow control | `19ed82ae-ed21-4c9d-4145-228e63fe0000` | `serial_service_uuid.inc:9-10` | Read, Notify, 4 bytes (`serial_service.c:43-52`) | `overflowServiceUuid` |
| RPC status | `19ed82ae-ed21-4c9d-4145-228e64fe0000` | `serial_service_uuid.inc:11-12` | Read, Write, Notify, 4 bytes (`serial_service.c:53-62`) | `resetCharUUID` |

The app names RX and TX from the phone's point of view, so they are swapped relative to the firmware names. The app subscribes to `…61fe…` and writes to `…62fe…` (A4:L24-39, A5:L48-56, A5:L75-81).

Every characteristic in the serial service carries `ATTR_PERMISSION_AUTHEN_READ` and, where writable, `ATTR_PERMISSION_AUTHEN_WRITE` (`serial_service.c:30`, `:40`, `:50`, `:60`). An unpaired central cannot read or write any of them.

Sizes:

- Maximum characteristic value: 486 bytes; maximum single stack update: 243 bytes (`serial_service.h:14-15`).
- Firmware-to-phone data is split into pieces of at most `max_packet_size` (initially 486, `bt.c:154`; updated to MTU minus 3 on an MTU exchange event, `gap.c:229-236`, `bt.c:324-326`), and the firmware waits for the indication confirmation before sending the next piece (`bt.c:217-246`, `serial_service.c:130-139`).
- The stack's maximum ATT MTU is 414 (`targets/f7/ble_glue/app_conf.h:63`). The app requests 512 (A3:L12, A2:L67); the negotiated value is therefore bounded by 414. How a value longer than the negotiated MTU reaches the phone is handled inside ST's closed stack and the phone's BLE library and was not traced (**UNVERIFIED**).

**Flow control.** This is mandatory for a correct client.

- When a session opens, the firmware publishes its receive buffer size, 1024 (`RPC_BUFFER_SIZE`, `rpc.h:12`; passed at `bt.c:280-281`), as a 32-bit value with bytes reversed, so big-endian on the wire (`serial_service.c:177-193`).
- Each write to RX reduces the firmware's internal budget (`serial_service.c:104-105`). The firmware only logs a warning if the client exceeds it (`serial_service.c:97-103`); the bytes are then fed to a 1024-byte stream buffer with a 1-second timeout and can be dropped (`bt.c:193-199`).
- When the RPC thread has drained its buffer and the budget is at zero, the firmware resets the budget to 1024 and notifies the flow-control characteristic again (`rpc.c:203-207`, `serial_service.c:195-211`).
- The app reads the characteristic once, subscribes to notifications, parses the value as a big-endian int and never sends more than that many bytes until the next notification (A6:L61-66, A6:L83-94, A6:L96-125).

**RPC status.** The firmware sets it to 1 when a session is active and 0 otherwise (`serial_service.c:144-153`, `bt.c:282-283`, `:300-301`). Writing a zero to it asks the firmware to restart the serial profile, which drops the connection and resets the session (`serial_service.c:117-128`, `bt.c:203-212`). The app does exactly this to recover from a parse failure (A7:L30-42, A9:L65-69).

**Device Information service (0x180A).** Characteristics for manufacturer name, serial number, firmware revision, software revision and a custom "RPC version" characteristic, all requiring an authenticated read (`targets/f7/ble_glue/services/dev_info_service.c:46-101`).

- RPC version UUID: bytes at `targets/f7/ble_glue/services/dev_info_service_uuid.inc:1-2`, canonical `03f6666d-ae5e-47c8-8e1a-5d873eb5a933`, matching A1:L46-49.
- Its value is the ASCII string `"<major>.<minor>"` of the protobuf version (`dev_info_service.c:33`), which is `0.25` in this tree (`assets/protobuf/Changelog:3`; generated `build/f7-firmware-D/assets/compiled/protobuf_version.h:2-3`).
- Software revision is `"<githash> <branch> <branchnum> <builddate>"` and the characteristic labelled firmware revision carries the hardware target number (`dev_info_service.c:105-113`, `:69-79`).

**Battery service (0x180F).** Started by the same profile (`serial_profile.c:28`); the app reads battery level `0x2A19` and power state `0x2A1A` (A1:L50-57). Firmware-side UUIDs for this service were not individually checked (**UNVERIFIED**).

### 1.4 Advertising and discovery

- Advertised local name is `Flipper <name>`; the firmware writes `xFlipper …` and overwrites the first byte with the AD type (`targets/f7/furi_hal/furi_hal_version.c:96-105`). The app filters on the prefix `Flipper` and the MAC prefix `80:E1:26:` (A24:L6-7).
- Advertised 16-bit service UUID is `0x3080` OR-ed with the hardware colour (`serial_profile.c:50-55`, `:79-80`).
- GAP appearance `0x8600`, bonding enabled, pairing method "PIN code show" (`serial_profile.c:56-58`).
- Connection interval 7.5 ms to 45 ms (`serial_profile.c:46-48`, `:59-64`).

## 2. Wire protocol

### 2.1 Framing

Each message is one `PB.Main` protobuf, prefixed by its encoded length as a base-128 varint. Nothing else is on the wire: no magic, no checksum, no escape bytes.

- Firmware decode: `pb_decode_ex(…, &PB_Main_msg, …, PB_DECODE_DELIMITED)` (`rpc.c:271`).
- Firmware encode: `pb_encode_ex(…, PB_ENCODE_DELIMITED)` (`rpc.c:470`, `:476`).
- The firmware's own comment states why: protobuf cannot find message boundaries, so a varint is prepended (`rpc.c:308-311`).
- App encode: writes `varint32(size)` then the message (A8:L26-33). App decode: reads a varint byte by byte, then exactly that many bytes (A8:L35-63, A9:L59).

Messages are a byte stream, not packets. BLE write boundaries do not align with message boundaries; the app concatenates and splits freely (A6:L127-164).

### 2.2 The `Main` envelope

Defined at `assets/protobuf/flipper.proto:61-139` (**[PB]** `flipper.proto`):

- `command_id` (field 1): chosen by the client; the firmware echoes it in every response to that request. The app starts at 1 because 0 is the protobuf default, and wraps at `Int.MAX_VALUE` (A10:L48-49, A10:L174-190).
- `command_status` (field 2): `OK = 0` or an error from the enum at `flipper.proto:13-49`.
- `has_next` (field 3): more messages with the same `command_id` follow. Used in both directions.
- `content` (oneof): exactly one request, response or event. Tags are at `flipper.proto:66-137`.

Messages the firmware sends with `command_id = 0` are unsolicited: screen frames (section 6), virtual-display input events (`rpc_gui.c:269-278`), and the decode-error notice (`rpc.c:322`). The app routes anything whose `command_id` has no pending listener to a notification flow (A11:L52-59).

### 2.3 Session behaviour

- Subsystems registered per session: system, storage, app, GUI, GPIO, property, desktop (`rpc.c:37-66`).
- An unknown but decodable content tag returns `ERROR_NOT_IMPLEMENTED` with the request's `command_id` (`rpc.c:291-300`).
- A decode failure, or a zero-length message, is fatal for the session: the firmware sends `Empty` with `ERROR_DECODE` and `command_id = 0`, notifies the transport, and on BLE restarts the profile, dropping the link (`rpc.c:283-290`, `:305-337`).
- `StopSession` (tag 19) returns `OK` and asks the transport to close (`rpc.c:98-112`, `:406-411`).
- One handler runs at a time across all sessions: a global mutex wraps every handler call (`rpc.c:280-282`). A long storage operation on USB blocks BLE requests and the reverse.
- Each session runs on a 3072-byte worker thread (`rpc.c:413`).

### 2.4 Message families

All in `assets/protobuf/` (**[PB]**), with firmware handlers in `applications/services/rpc/`.

| Family | Proto | Main tags | Handlers registered at |
| --- | --- | --- | --- |
| System | `system.proto:6-95` | ping 5/6, reboot 31, device info 32/33, factory reset 34, datetime 35-37, alert 38, protobuf version 39/40, update 41/46, power info 44/45 (`flipper.proto:68-83`) | `rpc_system.c:315-343` |
| Storage | `storage.proto:6-99` | `flipper.proto:84-102` | `rpc_storage.c:741-778` |
| Application | `application.proto` | `flipper.proto:103-113`, `:130` | `rpc_app.c:532-556` |
| GUI | `gui.proto:6-52` | `flipper.proto:114-119` | `rpc_gui.c:423-439` |
| GPIO | `gpio.proto` | `flipper.proto:120-129` | `rpc_gpio.c:245-263` |
| Property | `property.proto:6-13` | 61/62 (`flipper.proto:131-132`) | `rpc_property.c:104-105` |
| Desktop | `desktop.proto` | `flipper.proto:133-137` | `rpc_desktop.c:109-118` |

There is no message family named "manifest". The only manifest-related RPC is `System.UpdateRequest.update_manifest`, a path to an update manifest on storage (`system.proto:68-70`, handled at `rpc_system.c:279-299`).

Notes that matter to a client:

- **Ping** echoes up to 1024 bytes (`system.options`, `PingRequest.data max_size:1024`) and rejects `has_next = true` (`rpc_system.c:26-29`).
- **DeviceInfo** and **PowerInfo** return one key/value per message with `has_next` set until the last (`rpc_system.c:90`, `:248`). Keys use `_` as separator (`rpc_system.c:115`).
- **Property.Get** takes a dotted key whose first segment is `devinfo`, `pwrinfo` or `pwrdebug` (`rpc_property.c:11-13`, `:78-87`). It returns matching pairs with `has_next = true`, then a final `Empty` with `OK` (`rpc_property.c:33-41`, `:69`). Other top-level keys return `ERROR_INVALID_PARAMETERS`.
- **GPIO** has seven requests: set pin mode, write pin, read pin, get pin mode, set input pull, get and set OTG (5 V) mode (`rpc_gpio.c:245-263`), with errors 58 and 59 (`flipper.proto:47-48`).
- **Desktop** `IsLockedRequest` answers with status only: `OK` means locked, `ERROR` means unlocked (`rpc_desktop.c:23-26`). `UnlockRequest` unlocks the desktop without a PIN (`rpc_desktop.c:29-40`); the app exposes this (A25:L20-26).

### 2.5 Version and compatibility handshake

There is no handshake message exchange that gates the session. Compatibility is advisory and decided by the client.

- Over BLE the app reads the RPC version characteristic (section 1.3), parses `major.minor`, and classifies the device: below 0.3 is "deprecated Flipper", 1.0 or above is "deprecated application", otherwise ready (A12:L31-32, A12:L99-116, A12:L139-143). A user setting can override the check (A12:L118-128).
- The same numbers are available in-band from `System.ProtobufVersionRequest` (`rpc_system.c:210-227`) and from the device-info keys `protobuf.version.major` and `protobuf.version.minor` (`targets/f7/furi_hal/furi_hal_info.c:358-362`).
- The app gates individual features on minimum protocol versions through `isSupported(version)` (A12:L80-97). Which feature needs which version was not surveyed (**UNVERIFIED**); the protobuf changelog lists when each message appeared (`assets/protobuf/Changelog:3-80`).

The version is derived at build time from the protobuf submodule's git tag (`scripts/fbt_tools/fbt_assets.py:116-117`). Changing the submodule changes what the firmware advertises.

## 3. Pairing

### 3.1 What the firmware requires

The firmware has no notion of a "paired mobile app". A search of `applications/services/rpc`, `applications/services/bt`, `applications/services/storage`, `targets/f7/ble_glue` and `targets/f7/furi_hal/furi_hal_bt.c` for `mobile`, `paired` and `quota` returns nothing. There is no application-level login, token or client identity in the RPC protocol either: `Main` has no such field (`flipper.proto:61-139`).

What exists is BLE link security:

1. On every connection the firmware sends a security request to the central (`targets/f7/ble_glue/gap.c:196-199`).
2. Pairing uses passkey entry with the Flipper as display-only device and MITM protection required; fixed PINs are forbidden (`gap.c:392-396`, `:409-418`). Bonding is on (`serial_profile.c:57`).
3. The firmware generates a random six-digit PIN and shows it on screen (`gap.c:216-226`; `bt.c:44-52`, `:87-97`). The user types it into Android's system pairing dialog.
4. Only on a successful pairing-complete event does the GAP layer report "connected" to the BT service (`gap.c:270-282`). A failed pairing terminates the link (`gap.c:272-278`). This is the only place `GapEventTypeConnected` is raised in `gap.c`.
5. The BT service opens the RPC session in response to that event (`bt.c:264-287`).

So RPC over BLE is unreachable before pairing, for two independent reasons: the session does not exist until pairing completes, and every characteristic needs an authenticated link (section 1.3).

For a reconnecting, already bonded phone, the same path is expected to run without a PIN prompt, with the stack raising pairing-complete after re-encryption. That behaviour lives in ST's closed coprocessor stack and was not confirmed from source (**UNVERIFIED**).

Bond keys persist in `/int/.bt.keys` (`applications/services/bt/bt_service/bt_keys_filename.h:3`, `bt_i.h:24`), which is physically on the microSD at `/ext/.int/.bt.keys` (section 5.1). "Forget all devices" deletes that store (`bt.c:577-578`). If the peer lost its bond, the firmware allows a rebond (`gap.c:247-250`).

USB and expansion-UART sessions need no pairing at all (`rpc_cli.c:40-62`).

### 3.2 What the official app does

- First pairing: connects with autoConnect off and, if the device is not already bonded, calls the Nordic library's `ensureBond()` (A23:L57-65, A23:L88-99). Android then shows the system passkey dialog.
- It requires the Device Information service to be present (A23:L81-84).
- Later connections: scans including stored bonded devices for the saved MAC, connects, waits up to 60 s for bonding, requests MTU 512, then discovers services (A2:L45-68, A3:L6-12).
- It then builds the serial API from the UUIDs in A1 and wraps it in the flow-control throttler (A4:L18-58).

"Becoming the paired mobile app" is therefore nothing more than holding a BLE bond with the Flipper. Any Android app on the same phone that has `BLUETOOTH_CONNECT` permission can use the existing bond; the firmware cannot tell apps apart.

## 4. What a KineticOS fork must keep, and what it may change

### 4.1 Must keep to stay compatible with the official app and qFlipper

| Item | Why | Source |
| --- | --- | --- |
| Serial service and characteristic UUIDs, properties and authenticated permissions | Hard-coded in the app | `serial_service_uuid.inc:2-12`; A1:L21-27 |
| Flow-control semantics: big-endian 32-bit free-space value, notified when the buffer drains | The app will not send without it | `serial_service.c:177-211`; A6:L83-125 |
| RPC status characteristic: write zero restarts the profile | The app's recovery path | `serial_service.c:117-128`; A7:L30-42 |
| Indication-acknowledged TX | Firmware pacing depends on confirmations | `bt.c:227-245`; `serial_service.c:130-139` |
| Device Information service with the RPC version characteristic returning `major.minor` in the range 0.3 up to but not including 1.0 | The app marks anything else unsupported | `dev_info_service.c:33`, `:91-101`; A12:L31-32, `:139-143` |
| Advertised name starting with `Flipper` | App scan filter | `furi_hal_version.c:96-105`; A24:L6 |
| Passkey pairing with bonding | Removing it either breaks Android pairing or removes all access control; "just works" is noted in-tree as not accepted by Android | `gap.c:392-408` |
| Varint-delimited `PB.Main` stream | Both ends hard-code it | `rpc.c:271`, `:470`; A8:L26-63 |
| Existing `Main` oneof tag numbers, field numbers and enum values | Protobuf compatibility | `flipper.proto:61-139` |
| `command_id` echo and `has_next` semantics | The app correlates on them | A10:L77-83; A11:L52-59 |
| nanopb size limits | Clients and firmware assume them | `assets/protobuf/storage.options`, `gui.options`, `system.options` |
| Storage handler behaviour in section 5 | App sync and file manager rely on it | `rpc_storage.c` |
| `ScreenFrame`: 1024 bytes, u8g2 tile layout, truthful `orientation` | The app decodes exactly this | `rpc_gui.c:150-157`, `:93-99`; A21:L14-15, `:70-74` |
| Input key and type enum values | Compile-time asserted against firmware enums | `rpc_gui.c:9-41` |
| Property and device-info key names | Clients look up fixed keys | `furi_hal_info.c:17-365` |

Keep the protobuf submodule pinned to an upstream tag. Since the advertised version is taken from that submodule's tag (`fbt_assets.py:116-117`), a fork-local protobuf change would either misreport the version or collide with a future upstream tag number.

### 4.2 May change without breaking the wire

- Anything on screen during pairing and connection: the PIN screen, status-bar icons, the RPC-active icon (`bt.c:20-52`, `rpc_gui.c:382-415`).
- Desktop, menus, apps and everything else that is not an RPC handler.
- Manufacturer and software-revision strings in the Device Information service. The app reads the software revision at first pairing only to log it (A23:L68-79). Other consumers of that string were not surveyed (**UNVERIFIED**).
- Connection interval preferences (`serial_profile.c:46-48`).
- Screen orientation. KineticOS can render in portrait as long as the `orientation` field reports it; the app rotates portrait frames on export (A22:L34-39). How the live view lays out a portrait frame was not checked (**UNVERIFIED**).

### 4.3 Extending for a KineticOS-specific companion

Options that do not disturb the official app, in order of least risk:

1. Use the existing RPC surface only. Storage, app start, button and `DataExchange`, GUI and property calls already cover file management, launching apps and remote control.
2. Carry fork-specific payloads in `App.DataExchangeRequest` (tag 65, `flipper.proto:113`) between the phone and a KineticOS app that registers for RPC.
3. Add fork-specific keys under the existing property categories. Unknown keys are harmless to other clients because the firmware filters by prefix (`rpc_property.c:33`).

Adding new `Main` oneof tags is possible, since an older client ignores unknown fields and the firmware answers unknown requests with `ERROR_NOT_IMPLEMENTED` (`rpc.c:291-300`), but it forks the schema from upstream and is not recommended.

KineticOS documentation states that it keeps SDK 88.2 and the official radio stack (`documentation/KineticOS.md:3`). Whether adding a second GATT service fits those constraints was not analysed (**UNVERIFIED**).

## 5. Storage RPC

### 5.1 Paths

- Roots are `/ext` (microSD), `/int` and `/any` (`applications/services/storage/storage.h:15-17`). Listing `/` returns exactly `any`, `int`, `ext` as directories (`rpc_storage.c:206-233`, `:267-270`).
- On this firmware `/int` is not internal flash. It is rewritten to `/ext/.int`, created on demand (`storage_processing.c:558-567`; `storage_internal_dirname_i.h:3`).
- Folders requested in the brief, as they exist in this tree:

| Folder | Path | Source |
| --- | --- | --- |
| NFC | `/ext/nfc` | `applications/main/archive/helpers/archive_browser.h:13` |
| RFID | `/ext/lfrfid` (not `rfid`) | `archive_browser.h:15` |
| Infrared | `/ext/infrared` | `applications/main/infrared/infrared_app_i.h:49` |
| U2F | `/ext/u2f` containing `key.u2f`, `cnt.u2f`, `assets/cert_key.u2f` | `applications/main/u2f/u2f_data.c:10-14` |
| Apps | `/ext/apps` | `applications/settings/desktop_settings/scenes/desktop_settings_scene_favorite.c:176` |
| App data and assets | `/ext/apps_data`, `/ext/apps_assets` | `applications/services/storage/storage_i.h:15-16` |

The U2F files are key material. The RPC applies no path-based protection: handlers pass the client's path straight to the storage API (for example `rpc_storage.c:361`, `:443`, `:522`). A companion app should not read, overwrite or delete `/ext/u2f` contents as part of general sync. The formats of those files and whether they are bound to the device were not examined (**UNVERIFIED**).

### 5.2 Calls

All requests are `Main` messages with a fresh `command_id`. Responses carry the same id.

**List a directory** — `storage_list_request` (tag 7) with `path`, optional `include_md5`, optional `filter_max_size` (`storage.proto:43-47`).

- Response: one or more `storage_list_response` (tag 8), at most 8 `File` entries each, `has_next = true` on all but the last (`rpc_storage.c:301-306`, `:334-335`; `storage.options`, `ListResponse.file max_count:8`).
- Each entry has `type`, `name`, `size`, and `md5sum` for files when requested (`rpc_storage.c:307-321`).
- Entries whose names contain non-ASCII or forbidden characters are silently omitted, as are files larger than `filter_max_size` when it is non-zero (`rpc_storage.c:235-250`; `lib/toolbox/path.c:109-131`).
- An empty directory yields a single response with zero entries. A missing directory yields `Empty` with a storage error (`rpc_storage.c:290-294`).
- With `include_md5` the firmware hashes every file in the directory before answering, while holding the global RPC lock (`rpc_storage.c:313-321`, `rpc.c:280-282`).

**Stat** — `storage_stat_request` (tag 24) returns `storage_stat_response` with `file.type` and `file.size` only; no name or hash (`rpc_storage.c:193-200`).

**Timestamp** — `storage_timestamp_request` (tag 59) returns a `uint32` timestamp (`rpc_storage.c:154-164`).

**Read a file** — `storage_read_request` (tag 9) with `path`.

- Response: a sequence of `storage_read_response` (tag 10) whose `file.data` holds up to 512 bytes, `has_next = true` until the last chunk (`rpc_storage.c:21`, `:361-398`).
- A zero-length file returns one response with empty data (`rpc_storage.c:383-393`).
- There is no offset or length parameter. Reads always start at byte 0 and run to the end (`storage.proto:53-55`).
- On failure the firmware sends `Empty` with the mapped storage error (`rpc_storage.c:401-404`).
- The app sends one `ReadRequest` and collects the response stream into a queue (A16:L23-35).

**Write a file** — a stream of `storage_write_request` (tag 11) messages that all share one `command_id`, each with `path` and `file.data` of at most 512 bytes, `has_next = true` on all but the last.

- The first message opens the file with create-always, so an existing file is truncated (`rpc_storage.c:437-444`).
- The firmware sends nothing until the final message (`has_next = false`), then one `Empty` with the status (`rpc_storage.c:459`, `:472-475`). On a write error it responds immediately and ends the stream (`rpc_storage.c:463-470`).
- Any other storage request, or a write with a different `command_id`, arriving mid-stream aborts the write with `ERROR_CONTINUOUS_COMMAND_INTERRUPTED` for the original id and closes the file (`rpc_storage.c:36-58`, `:432-435`).
- There is no append and no offset. The parent directory must already exist; whether `MkdirRequest` creates intermediate directories was not checked (**UNVERIFIED**).
- The app chunks at 512 (A13:L4, A14:L13, `:21-25`), sends each chunk with the same id (A10:L140-146), and cancels by sending an empty write with `has_next = false` (A15:L41-50).

**Other calls** — `mkdir` (tag 13, `rpc_storage.c:557-568`), `delete` (tag 12) with optional `recursive`, `rename` (tag 30), `md5sum` (tag 14), `info` (tag 28), `tar_extract` (tag 71), and internal backup create and restore (tags 42, 43).

- Deleting a path that does not exist returns `OK` (`rpc_storage.c:533-534`).
- Deleting a non-empty directory without `recursive` returns `ERROR_STORAGE_DIR_NOT_EMPTY` (`rpc_storage.c:525-532`).
- The app issues `mkdir`, `rename` and `delete` as single request and response pairs (A17:L51-59, `:68-78`; A18:L14-27).
- `md5sum` returns a 32-character hex string (`rpc_storage.c:595-607`; `storage.options`, `max_length:32`).

File-system errors map to `ERROR_STORAGE_*` codes at `rpc_storage.c:60-99`.

### 5.3 Limits; there is no quota

The RPC layer enforces no per-client, per-folder or per-session quota. The only space limit is the card itself, reported by `storage_info_request` on `/ext` as `total_space` and `free_space` in bytes (`rpc_storage.c:121-125`; `storage.proto:22-25`). A write that fills the card fails through the normal error path (`rpc_storage.c:455-470`).

Fixed limits a client must respect:

| Limit | Value | Source |
| --- | --- | --- |
| File data per message | 512 bytes | `rpc_storage.c:21`; `storage.options` (`File.data max_size:512`, documented as not enforced by nanopb) |
| Path length | 255 | `storage.options` (`*.path max_length:255`); `rpc_storage.c:19` |
| Entries per list response | 8 | `storage.options` (`ListResponse.file max_count:8`) |
| Names on write, mkdir, rename target, tar output | Printable ASCII `0x20`–`0x7E`, excluding ``\ < > * | " : ?`` in the last path component | `rpc_storage.c:424`, `:559`, `:631`, `:703`; `lib/toolbox/path.c:109-131` |
| Bytes in flight over BLE | 1024, replenished by flow control | `rpc.h:12`; section 1.3 |

The 512-byte data limit is a convention: the options file notes nanopb does not enforce it, and the write handler writes whatever size arrives (`rpc_storage.c:453-456`). Sending more is untested and risks exceeding the 1024-byte session buffer (**UNVERIFIED**).

## 6. GUI RPC and remote display

### 6.1 Screen streaming (Flipper to phone)

1. Client sends `gui_start_screen_stream_request` (tag 20).
2. Firmware replies `Empty`/`OK` with that `command_id`, or `ERROR_VIRTUAL_DISPLAY_ALREADY_STARTED` if already streaming (`rpc_gui.c:143-147`).
3. Firmware allocates one reusable `Main` holding a `gui_screen_frame` (tag 22) sized to the canvas buffer, starts a transmit thread, and registers a framebuffer callback (`rpc_gui.c:149-164`).
4. On every canvas commit the GUI calls each registered callback with the raw buffer and orientation (`applications/services/gui/canvas.c:70-85`). The RPC callback copies the buffer and wakes the transmit thread (`rpc_gui.c:84-102`).
5. The transmit thread sends the frame, then sleeps for one twentieth of the time the send took, capped at 500 ticks, to leave bandwidth for other traffic (`rpc_gui.c:104-131`).
6. Client sends `gui_stop_screen_stream_request` (tag 21); firmware tears down and replies `OK` (`rpc_gui.c:168-194`). Session close also tears down (`rpc_gui.c:475-488`).

Frame properties:

- Frames carry `command_id = 0`. The reusable message is allocated by `malloc` and its `command_id` is never assigned (`rpc_gui.c:152-157`); the firmware allocator zero-fills (`furi/core/memmgr.c:12-13`, `furi/core/memmgr_heap.c:467`). The app accordingly takes frames from its unsolicited-message flow, not from the start request's reply (A20:L80-86; A11:L52-59).
- Each frame is the full buffer: 1024 bytes for the 128×64 display (`gui.options`, `ScreenFrame.data max_size:1024`; buffer size computed at `canvas.c:92-95`).
- Layout is u8g2's: eight-pixel-tall rows of 128 bytes, each byte a vertical strip with bit 0 at the top. The app decodes pixel (x, y) as byte `(y / 8) * 128 + x`, bit `y & 7` (A21:L70-74).
- `orientation` reports the canvas orientation (`rpc_gui.c:77-82`, `:98-99`; `gui.proto:23-28`).
- There is no delta encoding, compression or frame-rate negotiation. A frame is sent only when the screen is redrawn, and frames are dropped implicitly if redraws outpace the link, because the single reusable buffer is overwritten (`rpc_gui.c:93-101`).

Remote input: `gui_send_input_event_request` (tag 23) with a key and an event type, published to the firmware's input pubsub as a software-sourced event (`rpc_gui.c:196-240`). The client must send press, then short or long, then release, as separate requests; the firmware warns on out-of-sequence events (`rpc_gui.c:224-235`) and releases any held keys when the session closes (`rpc_gui.c:449-460`).

### 6.2 Virtual display (phone to Flipper)

The reverse direction: `gui_start_virtual_display_request` (tag 26) puts a full-screen view port on the Flipper, and the client then pushes `gui_screen_frame` messages to draw on it (`rpc_gui.c:281-329`, `:356-380`). With `send_input = true` the Flipper forwards its button events to the client as `gui_send_input_event_request` messages with `command_id = 0` (`rpc_gui.c:258-279`, `:318-324`).

These incoming frames are drawn as XBM, a different bit layout from the outgoing u8g2 buffer; the firmware source flags this mismatch itself (`rpc_gui.c:297-299`, `:255`).

### 6.3 Screenshots versus streaming

The brief asked why the official app prefers screenshots to framebuffer streaming on 1.5.1. Neither codebase supports that premise:

- The protocol has no screenshot request. `gui.proto` defines only stream start and stop, `ScreenFrame`, input events and virtual display (`gui.proto:30-52`), and the firmware registers handlers for exactly those (`rpc_gui.c:423-439`).
- The app's remote-control screen uses streaming: it starts the stream when the screen is resumed and stops it when paused (A20:L59-78, `:102-107`, `:113-125`; A19:L48-62).
- The app's screenshot feature takes the bitmap already decoded from the latest stream frame, scales it by 8, rotates portrait frames, and writes a PNG on the phone (A22:L28-48). It sends nothing to the Flipper.

So on this firmware a "screenshot" is one frame of the stream, and a client that wants a single still must start the stream, wait for a frame, and stop it. A frame only arrives on the next redraw (`canvas.c:70-85`); whether a redraw is forced when streaming starts was not checked (**UNVERIFIED**).

Practical costs of streaming over BLE, from the source:

- About 1 KB per redraw, sent through 243-byte stack updates that each wait for an indication confirmation (`serial_service.h:15`, `serial_service.c:231-250`, `bt.c:227-245`). Achieved frame rate was not measured (**UNVERIFIED**).
- Frames share the single TX path with every other response, and the handler lock is not held while frames are sent, so file transfers and streaming compete for the link (`rpc_gui.c:104-131`).

## Open items

| Item | Status |
| --- | --- |
| Official Android app against a KineticOS build on hardware | Not tested |
| Reconnect of a bonded phone raises pairing-complete without a PIN | Inferred; inside ST's closed stack |
| Delivery of characteristic values longer than the negotiated MTU | Not traced |
| App's USB transport and how it enters RPC mode | Not read |
| Which app features require which protobuf minor version | Not surveyed |
| Battery service UUIDs on the firmware side | Not individually checked |
| `MkdirRequest` and intermediate directories | Not checked |
| Behaviour with file chunks above 512 bytes | Not tested |
| A redraw on stream start; BLE frame rate | Not checked or measured |
| App's live-view handling of portrait frames | Not checked |
| U2F file formats and device binding | Not examined |
| Whether the Play Store build matches `dev` at the pinned commit | Unknown |
