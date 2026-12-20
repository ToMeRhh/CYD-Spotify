# Clock on Now Playing and the screensaver

Short design (small change). Mocks were reviewed in the conversation; the chosen ones are
**B** (player) and **S1** (screensaver).

## Intent

Show the time on the device: a small clock on Now Playing, and a large one on the screensaver
photos. Today the only clock is the screensaver's no-photos fallback (64 px, drifting); the
time is otherwise only on the web page.

## Goals

- Now Playing: the current time, small, top-right of the info column.
- Screensaver: a large clock with the date, bottom-left of every photo, opposite the album card.
- Updates on the minute, without a full-screen fade.

## Non-goals

- Clock on the other screens (Library, Devices, Settings).
- 12-hour format, seconds, alarms.
- Changing quiet hours or the dark mode (screen stays off at night).

## Anti-goals

- The Now Playing layout must not shift around while running, other than once when NTP first sets the clock.
- No extra RAM held while the screensaver runs (no off-screen copy of the photo).
- The minute update must not blank or fade the whole screen.

## Constraints

- 320×240 panel. The screensaver draws straight to the panel with LovyanGFX while LVGL is paused,
  using 1-bit GFX fonts: no anti-aliasing, no alpha blending over photos.
- No PSRAM; the screensaver already allocates the 8 KB album thumbnail.
- Time comes from `src/clock.*` (NTP, POSIX TZ from settings). It can be unknown, e.g. before the first sync.

## Approaches (for updating the screensaver clock each minute)

1. **Redraw just the clock's box (picked).** Set a clip rect around the clock and date,
   decode the current photo again (LovyanGFX only writes pixels inside the clip), clear the
   clip, draw the new time. No extra RAM and no fade. Costs ~0.5 s of decoding once a minute.
   The old digits disappear for a moment before the new ones appear.
2. **Keep a copy of the pixels behind the clock.** Decode into a ~28 KB sprite at photo time,
   restore from it each minute. Instant, but too much RAM on this board.
3. **Re-render the whole screen each minute.** Simplest, but fades out and back in every minute.

## Design

### Now Playing (B)

- A label right-aligned to x = 312, near the top (y ≈ 7), `font_text_12`, `COL_TEXT2`, 24-hour
  `HH:MM` from `clock_text()`.
- While the clock is visible the title column starts lower (`COL_TOP` 8 → ~26), so the title has
  ~18 px less height to fit into; `title_pick_font` handles that as it does today.
- While the time is unknown the label is hidden and the column keeps its full height. When the
  clock becomes valid, the column is laid out again once.
- An LVGL timer (about 1 s) refreshes the text when it changes.

### Screensaver (S1)

- Clock: the existing 64 px Inter SemiBold font (`font_clock.h`), white with a 2 px black hard
  shadow (draw the text offset in black first). Bottom-left, 10 px margins.
  Widest time ("20:08") is ~183 px, which fits left of the 106 px album card.
- Date under the clock, e.g. `Sun, 20 Dec`, about 14 px, white with a 1 px black shadow. This needs
  a second small GFX font with ASCII letters, made by generalizing `tools/gen_clock_font.py`.
- Drawn as part of `render()` after the photo, and at each minute change by approach 1. The minute
  timer is separate from the photo timer.
- **No photos:** the same layout on black, replacing the drifting clock. The comment in
  `place_indicator` explains why a fixed spot is fine: an LCD doesn't burn in.
- Time unknown: no clock or date (with no photos, a black screen until NTP syncs).
- **Setting:** "Show clock on photos" checkbox on the web page's Screensaver card, on by default,
  stored in NVS with the other display settings. When off, photos show without a clock. The
  no-photos screen always shows the clock.

### Docs

- Update `docs/guide.md` and the web page's "drifting clock" text.

## Left to the builder

- Exact pixel positions, the date font size (13–15 px), and the timer interval on Now Playing.
- Whether the minute redraw also covers the shadow pixels (it must, so size the clip box to include them).
- Sim stubs (`tools/sim`) for the clock functions so `ui_now.cpp` still builds there.
