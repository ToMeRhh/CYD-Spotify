# Now Playing layout for the 2.8" CYD — design

Date: 2026-12-15 · Status: draft, awaiting approval

## Intent

The CYD's screen is 2.8" at 320×240, which works out to about 143 px per inch (1 mm ≈ 5.6 px). Its touch panel is resistive. On this
hardware the current Now Playing screen's buttons are too small: the bottom bar uses 40 px (7 mm) buttons and prev/next are 44 px. The
transport controls also sit off to one side, in the right column. The owner wants four changes:

1. Bigger buttons, sized for this screen.
2. Prev / play-pause / next bigger and centred on the screen.
3. Bigger album art.
4. Shuffle, repeat, devices and library moved into a menu. Like stays on the main screen.

A further, top-priority requirement: **the song title must be shown in full.** Today a single word wider than the 134 px title column is cut
off ("Californicat…"). At the current 20 px semibold size, "Californication" is 142 px wide.

## Goals

- Layout A ("control bar"), as chosen from the mockups. Art at the top left, track info to its right, a full-width seek bar, and a bottom row
  with like, prev, play, next and menu. Prev/play/next are centred on the screen.
- The title is shown as large as it fits, and never cut off at the end of a word.
- A ⋯ menu that opens a bottom sheet with large tiles for shuffle, repeat, devices and library.
- A native renderer on the dev machine that draws the real LVGL screens to PNG files. It is used to check layouts (tricky titles, menu
  open) without flashing the board.

## Non-goals

- Restyling the Library, Devices, Setup or screensaver screens.
- An interactive desktop simulator (SDL window, mouse as touch). PNG snapshots are enough for now.
- Album art bigger than 160 px. Option C's 184 px needs 66 KB in one block, on a chip with about 100 KB free. Upscaling the art inside LVGL
  is a possible later idea.

## Anti-goals

- A title that is still cut off, or one that keeps moving for ordinary-length names. Scrolling is only a last resort.
- Buttons that end up smaller than today's in any spot.
- Using noticeably more RAM. Art goes from 150 to 160 px (+5 KB, one block). New fonts live in flash only.

## Constraints

- ESP32 with no PSRAM; about 100 KB of heap is free while running (README). The art buffer is one block of `ART_SIZE² × 2` bytes.
- App partition: 2.3 MB. The firmware is currently 1.66 MB, leaving about 700 KB of headroom for new fonts.
- LVGL 9.6 (installed by `lvgl/lvgl@^9.3.0`), built with `lv_conf.h` from `include/`. Fonts are made by `tools/gen_fonts.sh`: Inter plus a Noto Sans Hebrew fallback, 4 bpp.
- Spotify sends titles of up to 127 bytes (`PlaybackState::title[128]`). These can be Hebrew or other right-to-left text (BIDI is on).

## Approaches considered

**How the overall layout fits together.** These three options were drawn as pixel-accurate mockups:

- **A · control bar** (chosen). The safest on memory, and it has the largest ordinary buttons.
- **B · centred stage.** Tapping the art plays or pauses, with tall skip strips on each side. The targets are huge, but tap-to-pause is a
  hidden gesture.
- **C · big art.** 184 px art, at the cost of smaller buttons and +21 KB of RAM.

**How long titles fit:**

- **Shrink to fit** (chosen). Step down a ladder of font sizes until every word fits whole within the allowed number of lines.
- **Marquee.** One line at a fixed size that scrolls. Rejected: you can't read it at a glance, and the moving text redraws all the time.
- **Full-width title row.** Rejected: the art would shrink to about 130 px.

The owner asked for the starting size to be larger than today's 20 px.

## Design

### Geometry (320×240, layout A)

| Element | Position / size | Notes |
|---|---|---|
| Album art | x 8, y 8, 160×160, radius 10 | `ART_SIZE` 150 → 160 |
| Right column | x 180 → 312 (132 wide), y 8 → ~164 | title, suffix, artist, time |
| Seek bar | x 8 → 312, y 172, 4 px tall | touch area y 158 → 182, mostly above the bar (see below) |
| Like | 48 px circle, centred (32, 210) | same look and behaviour as today's heart |
| Prev | 52 px, centred (104, 210) | 32 px icon |
| Play/pause | 56 px white circle, centred (160, 210) | 32 px icon, dark glyph |
| Next | 52 px, centred (216, 210) | 32 px icon |
| Menu (⋯) | 48 px, centred (288, 210) | needs a new `more_horiz` icon in the 24 px icon font |

The device line ("🔈 Living room") moves off the main screen and into the menu sheet. The title column then starts at y 8.

**Seek bar and bottom row touch areas** *(builder's call)*. The seek bar's touch area no longer reaches down into the bottom row. It is a
hidden hit-box from y 158 to 182 that passes its touches to the slider, so most of the grab area sits above the bar, over the art (which
doesn't respond to taps). The bottom-row buttons are created after the seek bar, so where the two touch areas still overlap (y 176 to
182, at the top edge of play), the buttons win. A slightly high tap on play pauses the song instead of jumping in the track.

### Right column, top to bottom

1. **Title.** Uses the fit rule below and fills any vertical space left over.
2. **Suffix** (if any). `font_text_12`, colour `COL_TEXT3`, one line, cut off with "…" if too long. See "Suffix split".
3. **Artist.** `font_text_14`, colour `COL_TEXT2`, one line, cut off with "…" if too long (as today).
4. **Time.** `font_text_12`, colour `COL_TEXT2`, pinned to the bottom of the column (around y 150). Shows elapsed and remaining, e.g.
   `1:23 · -2:22`.

Each item sits just below the one above it. Only the time row has a fixed position.

### Title fit rule

Font ladder, all Inter SemiBold with the Hebrew fallback: **28 → 24 → 20 → 17 → 14 px**. 28, 24 and 17 are new fonts, at about 40–70 KB of
flash each. 20 and 14 already exist as `font_text_20b` and `font_text_14b`. The title area is 132 px wide. Its height is whatever the column has left
once the suffix, the artist and the time row are placed.

For each size from largest to smallest, the size fits if **both**:
- every word is at most 132 px wide (measured with `lv_text_get_width` or a similar function), and
- the text wrapped to 132 px (`lv_text_get_size`) is no taller than the title area.

Use the first size that fits. If none fits, use 14 px and let the label scroll vertically through its lines, the last resort. At 14 px a
single word wider than 132 px is allowed to break in the middle. In that last-resort case, check in the LVGL 9.6 docs (the installed version) whether
`LV_LABEL_LONG_MODE_SCROLL` scrolls vertically when the text is taller than a fixed-height label. If it doesn't, cut the text off at the
last line with "…" instead.

Measured widths at the time of writing (132 px available):
- At 28 px: "Yellow" 89, "Otherside" 133. At 28 px, "Otherside" falls to 24 px.
- At 24 px: "Californication" is 170. It falls to 20 px (142, still too wide), then fits at 17 px (121).
- "Smells Like Teen Spirit" fits at 24 px over two or three lines.

Sizes have no line limit of their own, only the height of the title area. So a 28 px title can take three lines *(builder's
call; check how it looks in the renders)*.

The fit is worked out once per track change, in `now_update_playback`, when the title text changes. It is not redone on every tick.

### Suffix split

If the title contains `" - "` (e.g. "Don't Stop Me Now - Remastered 2011"), or a bracket starting with `(feat.`, `(with `, `[feat.` or
`(ft.`, split the title there. The part before the split is the title and gets the fit rule. The rest is the suffix, shown without the
leading `" - "`. A bracket suffix keeps its brackets. Split only once, at the first match. If the part before the split would be empty,
don't split.

### Menu sheet

- Tapping ⋯ dims the screen with a 60% black overlay and slides a sheet up from the bottom: 144 px tall, `COL_SURFACE`, top corners rounded
  14, 200 ms ease-out. A grab handle sits at the top.
- Four tiles, 68×76 each, `COL_SURFACE2`, radius 12, in a row at y 118 with 8 px gaps (x 12, 88, 164, 240). Each shows a 24 px icon above
  a 12 px label:
  - **Shuffle**: accent colour when on. Toggles and the sheet stays open.
  - **Repeat**: shows repeat or repeat-one, accent when on. Cycles through its modes and the sheet stays open.
  - **Devices**: closes the sheet, then goes to the Devices screen.
  - **Library**: closes the sheet, then goes to the Library screen.
- Below the tiles: "Playing on <device name>", in the accent colour, or "No active device".
- To close the sheet: tap the dimmed area, or drag down on the sheet.
- Devices and Library *(builder's call)*: change screens right away. The open sheet slides off with the Now screen, and is reset to closed
  once the Now screen is unloaded (`LV_EVENT_SCREEN_UNLOADED`). Any other way of leaving the Now screen goes through the same path.
- The screensaver pauses LVGL rather than leaving the Now screen. It closes the sheet straight away, with no animation, before it starts,
  so the screen doesn't wake with the menu open.
- Shuffle and repeat tiles change as soon as they're tapped, the way like and play/pause already do, and the network reply confirms or
  corrects them.

### Native renderer (`tools/sim/`)

- A small host build (CMake or Make, using the system gcc/g++). It compiles:
  - LVGL from `.pio/libdeps/cyd/lvgl`, which needs one `pio run` beforehand. The build reads that path and fails with a clear message if
    it's missing.
  - The repo's `include/lv_conf.h`, `src/fonts/*.c`, and `src/ui/ui_now.cpp` plus whatever it needs from `src/ui/ui.cpp`.
- Stand-ins for the firmware-only parts: `Arduino.h` (`min`, `millis`, `String`, etc. as needed), FreeRTOS types, `net_send`, `ui_go`, and
  the display driver. No firmware source is changed just to make the sim build, except for small `#ifdef` hooks if they turn out to be
  unavoidable.
- Draws into a 320×240 RGB565 buffer with a flush callback and saves PNG files. Images go to `tools/sim/out/`, which is gitignored.
- Built-in scenarios, each its own PNG:
  - nothing playing
  - short title ("Yellow")
  - "Californication"
  - "Bohemian Rhapsody"
  - "Don't Stop Me Now - Remastered 2011"
  - "Smells Like Teen Spirit"
  - a "(feat. …)" title
  - a 120-character title
  - a Hebrew title
  - paused, and liked
  - menu open, with shuffle on and repeat-one

  Art is a flat test colour or a generated gradient.
- Run with one command, documented in a new "Development" section of the README.

## What's left to the builder

- The exact way to make the 28/24/17 px fonts in `gen_fonts.sh`, and the name of the new menu icon.
- Smaller pixel nudges that come out of the rendered PNGs (line spacing, padding), as long as the geometry table above holds roughly.
- How the sim stands in for Arduino and FreeRTOS.
