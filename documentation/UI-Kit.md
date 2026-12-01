# KineticOS UI Kit

These rules cover every KineticOS portrait screen on the Flipper Zero's 64 × 128 one-bit LCD. The [browser preview](../tools/kineticos-preview/index.html) implements them, and its metrics live in the `kit` constant in [simulator.js](../tools/kineticos-preview/simulator.js). All measurements are LCD pixels unless a rule names the browser page.

## Sources

| Source | What KineticOS takes from it |
| --- | --- |
| [Apple Human Interface Guidelines](https://developer.apple.com/design/human-interface-guidelines) | One primary action per screen, consistent control positions, labels that name the result, and icons with one meaning each. |
| Essential Project Gem | A tall, narrow display used as a single column: one task per screen, large type, and stacked blocks in place of side-by-side panes. |
| Official Flipper vertical views | The stock per-view orientation API, stock fonts, and the one-bit drawing style. Stock tools keep their own orientation. |

## Principles

1. Show one task and one primary action per screen.
2. Use a single column. Stack blocks vertically and never split the 64 px width into panes.
3. Keep every action in the same footer position with the same icon on every screen.
4. Give text room. Text never touches a screen edge, a frame, or another block.
5. Use square corners for status and rounded corners for controls, so shape tells the user what can be pressed.
6. Use the time and a small left-aligned "Kinetic" label for identity. KineticOS has no mascot and no large wordmark.

## Grid

| Zone | Rows (y) | Contents |
| --- | --- | --- |
| Header | 0–15 | Title at y = 4 or 5, left aligned at x = 4, and a 1 px rule from x = 4 to x = 59. The launcher shows the small "Kinetic" heading the same way. |
| Content | 16–111 | Rows, chips, result text, and tiles. |
| Footer | 112–127 | Three slots for 12 px icons or a short counter. |

The screen margin is 4 px on each side, which leaves a 56 px content column from x = 4 to x = 59. A focused row highlight may extend to x = 2 and x = 61. Nothing else enters the margin.

## Spacing

Use only these four steps. Align block tops to multiples of 4 where the fonts allow it.

| Step | Use |
| --- | --- |
| 4 px | Screen margin, gap between chips, gap between an icon and the row edge, minimum gap between any two blocks. |
| 8 px | Side padding inside a chip or banner, gap between a text group and a chip. |
| 12 px | Icon size, gap between unrelated groups. |
| 16 px | Header height, footer height, launcher row pitch. |

## Type

The LCD is one-bit, so the scale uses the stock firmware fonts without anti-aliasing or scaling tricks.

| Role | Stock font | Use |
| --- | --- | --- |
| Title | `FontPrimary` | Screen titles and the one result word that answers the task, such as Found. |
| Body | `FontSecondary` | Row labels, chip labels, hints, and result details. |
| Numerals | `FontBigNumbers` | The time on the lock screen and saver, and countdowns. |
| Entry | `FontKeyboard` | Text entry and fixed-width values such as UIDs. |
| Kinetic label | `FontPrimary` | The product name, typeset at run time, left aligned. It replaces the former Space Mono wordmark bitmap. |

Use sentence case. Write labels as short nouns, because the footer icon already supplies the verb. Limit a screen to two font roles plus the Kinetic label. Measure the time in `FontBigNumbers` in the emulator, and stack hours above minutes if it is wider than 56 px.

The preview draws text with a 5 × 7 stand-in font that is wider than `FontSecondary`. A label that fits the preview fits the device.

## Status chips and banners

A chip states a condition, such as a connection, a mode, or a score. It is never focusable.

| Property | Chip | Banner |
| --- | --- | --- |
| Corners | Square | Square |
| Height | 15 px, never under 14 px | 15 px, never under 14 px |
| Side padding | 8 px or more | 8 px or more |
| Text position | 4 px from the top and bottom edges | 4 px from the top and bottom edges |
| Width | Label width + 16 px, 56 px at most | 64 px, edge to edge |
| Longest label | 40 px | 48 px |
| Gap to the next chip | 4 px or more, horizontally and vertically | 4 px or more |
| Gap to other blocks | 4 px or more, 8 px preferred | 4 px or more |

- A filled chip (white text on black) marks an active or positive state. An outlined chip (1 px frame) marks a neutral or inactive state.
- Join a label and its value with a spaced middle dot, as in `Too clean · 0.91`. That label needs a banner, or two stacked chips, on the device.
- Center a chip row in the content column. Start a new line when the next chip would pass the 56 px column, and keep the 4 px gap between lines. Two chips share a line only when their labels total 20 px or less, so most device screens stack chips.
- Keep a chip opaque. Never draw a pattern, an icon, or a rule behind its label.
- Use at most three chips per screen.

On the browser page the same component uses 10 px side padding, a 24 px minimum height, 6 px gaps, and no corner radius. The state chip is filled pink (`#f4bfd0`) with dark text, and neutral chips are outlined.

## Footer actions

The footer has three 12 × 12 slots at y = 116. An icon keeps its meaning on every screen.

| Slot | x | Meaning |
| --- | --- | --- |
| Left | 4 | Position in a scrolling list (`3/8`) or a one-word result such as Sent. It is never an action. |
| Center | 26 | What OK does. |
| Right | 49 | What Back does. |

| Icon | Meaning |
| --- | --- |
| Right arrow | Open the focused item. |
| Check | Confirm the named request. |
| Circular arrows | Scan again. |
| Send | Transmit the focused command. |
| Corner arrow | Go back one level. |
| Cross | Cancel the operation in progress. |

Leave the center slot empty when OK does nothing. Use a full-width inverse bar in the footer only for a gesture that has no icon, such as `Back x3`. Write other gestures as one line of body text above the footer, such as `Hold Up Lock`.

## Icons

- Draw icons as one-bit pixel art on a 12 px grid for rows and the footer, and on a 16 px grid for tiles and single status glyphs. Use 1 px strokes and no gray, dither, or anti-aliasing.
- Take icons from the pinned [Pixelarticons](https://github.com/halfmage/pixelarticons/commit/c9ecc2da61afde85dbe539025e3d931c6152ad75) subset in `tools/kineticos-preview/assets/pixelarticons` before drawing a new one.
- The preview draws seven KineticOS glyphs on the same 12 px grid for tools the subset does not cover: RFID, remote, key, radio, iButton, GPIO, and apps. Replace each one when a matching Pixelarticons icon is pinned.
- Give each icon one meaning. An icon in a row identifies the destination, and an icon in the footer identifies an action.
- Invert the icon with its row when the row has focus.

The remote tiles (20 px glyphs) and the reader glyph (24 px) predate this rule and should move to 16 px.

## List rows

| Property | Value |
| --- | --- |
| Row | 60 × 14 at x = 2, or 60 × 15 on the launcher |
| Pitch | 15 px, or 16 px on the launcher |
| Focus | Filled rounded rectangle with radius 4 and inverted contents. One focused row per screen. |
| Icon | 12 px at x = 4, centered vertically |
| Label | Starts at x = 19 with an icon and x = 6 without one |
| Label budget | 39 px with an icon and 52 px without one |
| Visible rows | Six at most between the header and the footer |

- Use a short noun when the full name exceeds the budget. The destination's title carries the full name.
- When a list has more than six rows, scroll it, keep the focused row in view, and show the position in the left footer slot.
- Moving past either end wraps to the other end.
- Scroll a long focused label after an 800 ms hold. Never shrink or clip it mid-letter.

## Controls

Controls keep rounded corners: radius 4 for rows and tiles, and radius 3 for controls under 12 px tall. Remote tiles are 24 × 22 in two columns, with the focused command named below the grid.

## Contrast

- Draw black on white by default.
- Reserve inversion for the focused control, a filled chip, and the footer gesture bar.
- Keep at least 1 px of white between any two black shapes, and 4 px between blocks.
- Never place text over a pattern or texture. A dot-matrix texture is decoration and stays outside text and chips.
- Use strokes of 1 px or more and text no smaller than `FontSecondary`.
- Check legibility on hardware in ambient light before approving a layout. The emulator cannot show it.

## Lock screen and saver

Both screens show the time centered in `FontBigNumbers` and the small "Kinetic" label left aligned under it, and nothing pictorial. The lock screen adds the "Back x3" hint for one second after a key press when no PIN is set. The PIN entry is the stock landscape screen. The saver adds one hint line at most.
