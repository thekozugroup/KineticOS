# KineticOS Apps library

This is the plan for a public GitHub repository named `KineticOS-Apps`. It collects third-party Flipper apps rebuilt for KineticOS, with portrait layouts where the app has been adapted. Nothing here exists yet.

KineticOS keeps the stock SDK 88.2 symbol table, so an app built for official firmware 1.5.1 loads unchanged. The library adds two things on top: a build that is checked against that SDK on every change, and a record of which apps have been adapted to the 64 × 128 portrait screen.

## Repository layout

```text
KineticOS-Apps/
  README.md
  CONTRIBUTING.md
  catalog.json                 generated; do not edit by hand
  schema/app.schema.json       validates each app.json
  apps/
    <Category>/<appid>/
      app.json                 catalog entry for this app
      README.md                what it does, controls, credits
      CHANGELOG.md
      screenshots/             64 x 128 PNG captures for portrait apps
      src/                     application.fam and sources, or a pinned submodule
  tools/
    build_catalog.py           merges every app.json into catalog.json
    check_portrait.py          checks screenshot sizes and manifest fields
  .github/workflows/build.yml
```

Categories follow the official catalog: Bluetooth, Games, GPIO, Infrared, iButton, Media, NFC, RFID, Sub-GHz, Tools, USB.

Small ports keep their source under `src/`. A port of an actively maintained app uses a Git submodule pinned to a commit, so upstream history and licence stay intact.

## Catalog format

The official catalog stores one `manifest.yml` per app that points at a Git commit and a subdirectory. Each `app.json` mirrors those fields and adds a `kineticos` block. [Official catalog manifest documentation](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Manifest.md) · [Official app sources](https://github.com/flipperdevices/flipperzero-good-faps)

```json
{
  "id": "metronome",
  "name": "Metronome",
  "category": "Media",
  "version": "1.4",
  "short_description": "Tap or dial a tempo and hear the beat.",
  "description": "@README.md",
  "changelog": "@CHANGELOG.md",
  "author": "Original author",
  "license": "MIT",
  "screenshots": ["screenshots/1.png"],
  "sourcecode": {
    "type": "git",
    "location": {
      "origin": "https://github.com/example/metronome.git",
      "commit_sha": "0000000000000000000000000000000000000000",
      "subdir": "."
    }
  },
  "kineticos": {
    "sdk_api": "88.2",
    "orientation": "portrait",
    "portrait_status": "adapted",
    "ui_kit": true,
    "radio": "none",
    "tested": ["emulator"]
  }
}
```

| Field | Values |
| --- | --- |
| `orientation` | `portrait`, `landscape`, or `both` |
| `portrait_status` | `adapted`, `partial`, or `stock`. A `stock` app runs as its author laid it out. |
| `ui_kit` | `true` only when every item in the checklist below passes |
| `radio` | `none`, `receive`, or `transmit`, with the technology named in the README |
| `tested` | Any of `emulator` and `hardware`. Leave out what was not tested. |

`catalog.json` is the array of all entries plus a `generated_at` date and the SDK version. The example values above are placeholders. Upstream fields keep their upstream meaning so an entry can be converted back to `manifest.yml` for submission to the official catalog.

## Submitting a port

1. Open an issue naming the app, its source, and its licence. Ports need a licence that allows redistribution. Keep the original author credit and licence file.
2. Add `apps/<Category>/<appid>/` with `app.json`, a README, and either the source or a pinned submodule.
3. Build locally with `ufbt` against the SDK the workflow uses.
4. For a portrait port, add emulator captures of each main screen at 64 × 128 and complete the checklist in the pull request.
5. State what was tested and on what. An app that transmits must say which bands and protocols it uses and must work under the official transmit policy.
6. A maintainer reviews the diff against upstream, then merges once the build passes.

Apps whose main purpose is jamming, spamming nearby devices, or cloning access credentials the user does not own are out of scope.

## Portrait adaptation checklist

The rules come from `documentation/UI-Kit.md` in the firmware repository. That document is the authority; this list is the review form.

- [ ] Every view the user reaches calls `view_set_orientation(view, ViewOrientationVertical)`, including stock modules such as Widget.
- [ ] Layouts are drawn for 64 × 128. Nothing is clipped at the right edge and no text relies on a 128-pixel line.
- [ ] The title sits in the 16-pixel header in the primary font, and long names scroll or wrap.
- [ ] Status chips have at least 8 pixels of side padding and still fit the 64-pixel width. Filled chips mark an active state and outlined chips a neutral one.
- [ ] The footer shows the OK action icon in the centre and Back or Cancel at the right, in the same positions on every screen.
- [ ] Footer icons are the kit's 12 × 12 pixel icons, and each one matches what the key does on that screen.
- [ ] Up and Down move through lists in the upright view. Back always leaves the current screen.
- [ ] Empty, error, and busy states have their own portrait layout.
- [ ] Text keyboards and other stock landscape modules are either replaced or reached deliberately, with the orientation change expected by the user.
- [ ] Captures of each main screen are in `screenshots/` at exactly 64 × 128.
- [ ] The app was run in the emulator, and the pull request says whether it was also run on hardware.

## Continuous integration

Each pull request builds only the apps it touches. A weekly run builds everything to catch SDK drift.

```yaml
name: Build
on:
  pull_request:
  schedule:
    - cron: "0 6 * * 1"
jobs:
  changed:
    runs-on: ubuntu-latest
    outputs:
      apps: ${{ steps.list.outputs.apps }}
    steps:
      - uses: actions/checkout@v4
        with:
          fetch-depth: 0
          submodules: recursive
      - id: list
        run: python3 tools/list_changed_apps.py >> "$GITHUB_OUTPUT"
  build:
    needs: changed
    if: needs.changed.outputs.apps != '[]'
    runs-on: ubuntu-latest
    strategy:
      fail-fast: false
      matrix:
        app: ${{ fromJson(needs.changed.outputs.apps) }}
    steps:
      - uses: actions/checkout@v4
        with:
          submodules: recursive
      - uses: flipperdevices/flipperzero-ufbt-action@v0.1
        id: ufbt
        with:
          app-dir: ${{ matrix.app }}/src
          sdk-url: ${{ vars.KINETICOS_SDK_URL }}
      - uses: actions/upload-artifact@v4
        with:
          name: ${{ github.sha }}-${{ strategy.job-index }}
          path: ${{ steps.ufbt.outputs.fap-artifacts }}
  catalog:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - run: python3 tools/build_catalog.py --check
      - run: python3 tools/check_portrait.py
```

`KINETICOS_SDK_URL` points at one pinned SDK archive: either the official 1.5.1 SDK, which has the same 88.2 API, or an SDK published with a KineticOS release. Pinning matters because the release channel moves to newer API versions. The workflow above is a draft. Confirm the action's input names and the SDK archive address against the [ufbt action](https://github.com/flipperdevices/flipperzero-ufbt-action) before the first run.

The `catalog` job fails when `catalog.json` is out of date, when an `app.json` breaks the schema, or when a portrait app's screenshots are not 64 × 128. Layout quality is still a human review; the script cannot judge it.

## Releases

Tag a release for each KineticOS firmware release. Attach the built `.fap` files and `catalog.json`. Each entry records the SDK API it was built against, and the firmware's loader refuses an app whose API version does not match.

## Open questions

- Whether firmware-only icons, such as the footer action icons, should be exported through the SDK. Today each app carries its own copies, as `applications_user/findmyflipper` does.
- Whether the device or the companion phone app should read `catalog.json` directly.
- Who reviews ports that use the radio.
