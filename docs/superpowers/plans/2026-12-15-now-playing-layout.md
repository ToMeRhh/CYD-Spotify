# Now Playing layout (2.8") Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rebuild the Now Playing screen as layout A, which has larger centred transport controls, 160 px album art and a ⋯ menu sheet.
Song titles are shown in full by stepping down a 28 → 24 → 20 → 17 → 14 px font ladder. The work starts with a native renderer, which
draws the real LVGL screens to PNG files on the dev machine.

**Architecture:** The firmware UI stays in `src/ui/`:
- The title logic (splitting off the suffix and choosing a font size) lives in a new file of its own, `src/ui/title_fit.*`. It only needs
  LVGL fonts, so it can be tested on the dev machine.
- `ui_now.cpp` gets the new layout and the menu sheet.
- `tools/sim/` is a shell-script host build. It compiles the installed LVGL, the repo's fonts, `ui.cpp`, `ui_now.cpp` and `title_fit.cpp`
  against small stand-in headers. Its two programs are `title_fit_test` (assert-based tests) and `render` (writes PNGs, checks the layout
  and simulates taps).

**Tech Stack:** C++ (Arduino-ESP32 3.x via pioarduino), LVGL 9.6.0, LovyanGFX, lv_font_conv 1.5.3 (via `npx`), host gcc/g++. This
machine has **no `make` and no `cmake`**, so the sim builds with a bash script.

**Spec:** `docs/superpowers/specs/2026-12-15-now-playing-layout-design.md`. Read it in full: geometry table, fit rule, suffix split, menu
sheet.

## Global Constraints

- Screen 320×240. All geometry comes from the spec's table; nudges of a few px after looking at the renders are fine.
- `ART_SIZE` goes from 150 to 160. No other RAM may be added. New fonts live in flash only.
- Title font ladder: Inter SemiBold 28, 24, 20, 17, 14, each with the Noto Sans Hebrew fallback. The 14 and 20 px fonts already exist
  (`font_text_14b`, `font_text_20b`).
- The title column is 132 px wide (x 180 → 312).
- LVGL is 9.6.0, installed at `.pio/libdeps/cyd/lvgl`. Its text-measuring API takes an `lv_text_attributes_t` (see
  `src/misc/lv_text_private.h`). Check every LVGL call against the installed headers, not memory.
- Firmware must build for both `pio run -e cyd` and `pio run -e cyd2usb`.
- Firmware sources change only for the feature itself. Small `#ifdef CYD_SIM` hooks are allowed only if a stand-in header can't do the job.
- Work only inside this worktree. Don't touch the main checkout at `/root/dev/CYD-Spotify`, except to copy the font cache from its
  `tools/.fonts/` (read-only).

## Review Focus

1. **Hebrew / right-to-left titles.** They must split and fit like Latin ones, and must not be cut short by the byte-based word scan. This
   is pinned by `fit_hebrew` (Task 2) and the `hebrew` render (Task 3).
2. **A high tap on play.** A tap at y 178 over play must hit play, not the seek bar. Pinned by `hit_play_top` (Task 3).
3. **Nothing playing / no device.** The placeholder title fits, like is dimmed, and the menu opens and shows "No active device". Pinned by
   the `idle` and `menu_no_device` renders (Tasks 3 and 4).
4. **Very long podcast episode names.** These take the last resort (14 px, scrolling or "…") without overflowing into the artist and time
   rows. Pinned by the `long120` render's bounds check (Task 3).
5. **Leaving the Now screen with the menu open, then coming back.** The menu must be closed on return. That covers Devices or Library
   from the sheet, and the screensaver's `ui_resume_now_playing` / `ui_repaint`. Pinned by `menu_reset_on_return` (Task 4).

---

### Task 1: Native renderer that draws today's Now Playing screen

**Files:**
- Create: `tools/sim/build.sh`: compiles LVGL sources, `src/fonts/*.c`, the listed UI sources and the sim sources into objects under
  `tools/sim/build/`. It runs compiles in parallel (`xargs -P`), skips objects that are newer than their source, and links `render` (and
  later `title_fit_test`).
  - `LVGL_DIR` defaults to `.pio/libdeps/cyd/lvgl`. If that is missing, the script prints `run 'pio run -e cyd' once first` and exits 1.
  - Include order: `tools/sim/shim`, then `include`, then `src`, then `$LVGL_DIR/..`. Defines: `-DLV_CONF_INCLUDE_SIMPLE
    -DLV_LVGL_H_INCLUDE_SIMPLE -DCYD_SIM`.
- Create: `tools/sim/shim/Arduino.h`, `tools/sim/shim/freertos/FreeRTOS.h`, `tools/sim/shim/freertos/semphr.h`: just enough for
  `model.h`, `ui.cpp` and `ui_now.cpp` to compile (`min`/`max`, `millis`, `String` if referenced, the semaphore types).
- Create: `tools/sim/sim_stubs.cpp`: stand-ins for everything `ui.cpp` and `ui_now.cpp` link against but the sim doesn't build. That
  covers `net_send`, `g_model` / `ModelGuard` / `scopy` (or compile `src/model.cpp` if it builds cleanly against the shims),
  `setup_create` / `lib_*` / `dev_*` (each screen an empty `lv_obj_create(nullptr)`), and the display functions `ui.cpp` uses.
  - `net_send` records its last `Cmd` and argument in globals the tests can read: `Cmd sim_last_cmd; int32_t sim_last_arg; int
    sim_cmd_count;`.
- Create: `tools/sim/render.cpp`: the `main()` and the scenario runner.
  - Set-up: `lv_init()`, a 320×240 `LV_COLOR_FORMAT_RGB565` display with a full-frame buffer and a flush callback that copies into a
    framebuffer, a fake tick, `ui_init()`, then `ui_go(Screen::Now)`, finishing the screen animation by advancing the tick.
  - Each scenario builds a `PlaybackState`, calls `now_update_playback`, optionally calls `now_update_art` with a generated 160×160
    gradient, renders, and writes `tools/sim/out/<name>.png`.
  - PNG writing is a small built-in encoder (stored/uncompressed deflate blocks, CRC32, Adler-32), with no library.
  - Exit code: 0 if every check passed. Otherwise 1, after printing each failure as `FAIL <scenario>: <reason>`.
- Create: `tools/sim/sim.sh`: one command for building and running, `tools/sim/sim.sh [render|test]`.
- Modify: `.gitignore`: add `tools/sim/build/` and `tools/sim/out/`.
- Modify: `README.md`: add a `## Development` section before `## How it works`, with three lines: run `pio run -e cyd` once, then
  `tools/sim/sim.sh render`, and the PNGs land in `tools/sim/out/`.

**Interfaces:**
- Produces: `tools/sim/sim.sh render` and `tools/sim/sim.sh test`.
- Produces, in `render.cpp`, helpers later tasks use:
  ```cpp
  struct Scenario { const char* name; PlaybackState pb; bool with_art; bool open_menu; };
  void sim_render(const char* name);                      // lv_refr_now + write out/<name>.png
  lv_obj_t* sim_hit(int x, int y);                        // lv_indev_search_obj(lv_screen_active(), &pt), or the top layer first
  void sim_click(lv_obj_t* obj);                          // send PRESSED, RELEASED, CLICKED
  void sim_advance(uint32_t ms);                          // move the fake tick on and run lv_timer_handler until it catches up
  void sim_fail(const char* scenario, const char* why);   // record a failure; main returns 1
  ```
- Produces: `PlaybackState sim_pb(const char* title, const char* artist, bool playing)`, a filled-in playback state with a device named
  "Living room", a 3:45 duration and 1:23 progress.

- [ ] **Step 1:** Copy the font cache so no download is needed: `cp -r /root/dev/CYD-Spotify/tools/.fonts tools/.fonts`.
- [ ] **Step 2:** Write the shims, stubs, `render.cpp` with two scenarios (`idle`: nothing playing, `californication`: title
  "Californication", artist "Red Hot Chili Peppers"), `build.sh`, `sim.sh`, and the `.gitignore` and README changes.
- [ ] **Step 3:** Run `tools/sim/sim.sh render`. Expected: exit 0, and `tools/sim/out/idle.png` and `tools/sim/out/californication.png`
  exist.
- [ ] **Step 4:** Open both PNGs with the Read tool. Expected: today's layout, with `californication.png` showing the title cut to
  "Californicat…". This is the bug the next tasks fix, and seeing it confirms the renderer is faithful.
- [ ] **Step 5:** Run `pio run -e cyd`. Expected: SUCCESS (no firmware file changed).
- [ ] **Step 6:** Commit: `git add tools/sim .gitignore README.md && git commit -m "Add a native LVGL renderer for the UI (tools/sim)"`.

### Task 2: Title split and font fit, with three new title fonts

**Files:**
- Modify: `tools/gen_fonts.sh`: add `text_font font_text_28b Inter-SemiBold.ttf 28`, `font_text_24b … 24` and `font_text_17b … 17`. Add
  `0xe5d3` (more_horiz) to `ICONS`.
- Create (generated): `src/fonts/font_text_28b.c`, `font_text_24b.c`, `font_text_17b.c`. The existing font files are regenerated too.
  Check `git diff --stat src/fonts`: only the icon fonts may change, and only because of the added icon. If other existing fonts change,
  restore them with `git checkout src/fonts/font_text_{12,14,14b,20b}.c`.
- Modify: `src/ui/theme.h`: `LV_FONT_DECLARE` the three new fonts, and add `#define ICON_MORE_HORIZ "\xEE\x97\x93"`.
- Create: `src/ui/title_fit.h`, `src/ui/title_fit.cpp`.
- Create: `tools/sim/test_title_fit.cpp`, plus a `title_fit_test` target in `build.sh` and a `test` mode in `sim.sh`.

**Interfaces:**
- Produces, in `src/ui/title_fit.h`:
  ```cpp
  struct TitleParts { char main[128]; char suffix[128]; };   // suffix "" when there is none
  void title_split(const char* title, TitleParts* out);
  // Index of the first font in `fonts` where every word is <= width and the wrapped text is <= max_h tall; -1 if none.
  int title_pick_font(const char* text, const lv_font_t* const* fonts, int n, int32_t width, int32_t max_h, int32_t line_space);
  extern const lv_font_t* const TITLE_FONTS[5];             // 28b, 24b, 20b, 17b, 14b
  ```
- Split rule, from the spec: split at the first `" - "`, or at the first bracket opening `(feat.`, `(with `, `[feat.` or `(ft.`
  (case-insensitive), whichever comes first. The suffix drops a leading `" - "` and keeps brackets. If `main` would be empty, don't split.
  Trim trailing spaces from `main`.
- Word scan: words are separated by ASCII spaces only. Measure each word's full UTF-8 byte length with `lv_text_get_width`, so Hebrew
  multi-byte words are measured whole.

- [ ] **Step 1: Write the failing tests** in `tools/sim/test_title_fit.cpp`, a plain `main` with a `CHECK(cond)` macro that prints
  file:line and counts failures:
  ```cpp
  // split
  split("Don't Stop Me Now - Remastered 2011") -> main "Don't Stop Me Now", suffix "Remastered 2011"
  split("Señorita (feat. Camila Cabello)")     -> main "Señorita", suffix "(feat. Camila Cabello)"
  split("Stay (with Justin Bieber)")           -> main "Stay", suffix "(with Justin Bieber)"
  split("Yellow")                              -> main "Yellow", suffix ""
  split(" - Intro")                            -> main " - Intro" unchanged (empty main -> no split)
  split("A - B - C")                           -> main "A", suffix "B - C"
  // fit: width 132, max_h 110, line_space 0, TITLE_FONTS
  pick("Yellow") == 0                 // 28 px
  pick("Otherside") == 1              // 133 px at 28 -> 24 px
  pick("Californication") == 3        // 170 @24, 142 @20 -> 17 px
  pick("Smells Like Teen Spirit") <= 1
  pick(<120-char string of 12-letter words>) == -1 || index == 4   // whichever the 110 px height gives; assert it is not 0..2
  fit_hebrew: pick("שיר ארוך מאוד עם הרבה מילים") >= 0, and the pick matches the font where lv_text_get_size's width <= 132
  pick("Supercalifragilisticexpialidocious") == -1   // one word wider than 132 even at 14 px (224)
  ```
- [ ] **Step 2:** Run `tools/sim/sim.sh test`. Expected: it fails to build, because `title_fit.h` and the new fonts don't exist yet.
- [ ] **Step 3:** Update `gen_fonts.sh`, run it, and check the `git diff --stat src/fonts` rule above. Add the declarations and the icon to
  `theme.h`.
- [ ] **Step 4:** Implement `title_split`, `title_pick_font` and `TITLE_FONTS` in `src/ui/title_fit.cpp`.
- [ ] **Step 5:** Run `tools/sim/sim.sh test`. Expected: `title_fit_test: all checks passed`, exit 0.
- [ ] **Step 6:** Run `pio run -e cyd`. Expected: SUCCESS. Write down the flash used compared with Task 1 (should be about +150 KB, and
  must stay under the 2.3 MB app partition).
- [ ] **Step 7:** Commit: `git add tools/gen_fonts.sh src/fonts src/ui/theme.h src/ui/title_fit.* tools/sim && git commit -m "Title
  split and shrink-to-fit with 28/24/17 px title fonts"`.

### Task 3: Layout A on the Now Playing screen

**Files:**
- Modify: `include/config.h:52`: `ART_SIZE 150` → `160`.
- Modify: `src/ui/ui_now.cpp`: all of `now_create`, `now_update_playback` and `now_tick`, plus `bar_button` (removed or replaced).
- Modify: `tools/sim/render.cpp`: the full scenario list and the layout checks.

**Interfaces:**
- Consumes: `title_split`, `title_pick_font`, `TITLE_FONTS` (Task 2), `ICON_MORE_HORIZ`, and the sim helpers (Task 1).
- Produces, for Task 4: `btn_menu` (`lv_obj_t*`) in `ui_now.cpp`'s anonymous namespace. Its click handler is `on_menu` and starts empty.
- Layout behaviour, from the spec:
  - The right column stacks title, then suffix (`font_text_12`, `COL_TEXT3`, LONG_DOT, height 16), then artist (`font_text_14`,
    `COL_TEXT2`, LONG_DOT, height 19).
  - The time row is a single `font_text_12` label at y 150, x 180, reading `"1:23 · -2:22"`. It updates in `now_tick`.
  - Title height available = `150 − 4 − 8 − (suffix ? 16 + 2 : 0) − 19 − 4`.
  - The title label is `LV_LABEL_LONG_WRAP` at the chosen font. If `title_pick_font` returns -1, use `font_text_14b` with a fixed height
    equal to the available height, and `LV_LABEL_LONG_MODE_SCROLL` if `lv_label.c` scrolls vertically in 9.6, otherwise LONG_DOT.
    Record which one you used in the commit message.
  - Pick the font only when the title text changes, not on every playback update.
  - The seek slider sits at y 172, with `ext_click_area` 0. A transparent clickable hit-box object covers x 0 → 320, y 158 → 182, is
    created *before* the bottom-row buttons, and forwards PRESSED/PRESSING/RELEASED/PRESS_LOST to the slider. Use the slider's own
    input handling: set the slider value from the touch x and reuse `on_seek`.
  - The bottom row uses `ui_icon_button` at the table's sizes and centres: like 48 at (32, 210), icon font 24; prev and next 52, icon font
    32; play 56, white; menu 48, icon font 24.
  - The device line objects (`dev_icon`, `dev_label`) are removed from this screen.

- [ ] **Step 1: Write the failing checks** in `render.cpp`. Scenarios: `idle`, `yellow`, `californication`, `bohemian`, `dontstop`
  ("Don't Stop Me Now - Remastered 2011"), `smells`, `feat` ("Señorita (feat. Camila Cabello)"), `long120`, `hebrew`,
  `paused_liked`. Checks:
  ```text
  layout:        btn coords (lv_obj_get_coords) within ±2 px of the spec table for like, prev, play, next, menu; art at (8,8) 160x160
  title_full:    for every scenario except long120, the title label's text == title_split(...).main and its font index != -1
  title_font:    yellow -> font_text_28b, californication -> font_text_17b
  no_overlap:    title bottom <= suffix/artist top; artist bottom <= time row top (150); applies to long120 too
  hit_play_top:  sim_hit(160, 178) is the play button
  hit_seek:      sim_hit(100, 165) is the seek hit-box (or the slider)
  hit_like:      sim_hit(32, 210) is the like button
  ```
- [ ] **Step 2:** Run `tools/sim/sim.sh render`. Expected: exit 1, with FAIL lines for layout, title_full (californication), title_font,
  hit_play_top and others.
- [ ] **Step 3:** Implement the layout in `ui_now.cpp` and the `ART_SIZE` change.
- [ ] **Step 4:** Run `tools/sim/sim.sh render`. Expected: exit 0.
- [ ] **Step 5:** Open every PNG in `tools/sim/out/` with the Read tool. Fix anything that looks wrong but passes the checks, such as text
  touching edges, the suffix crowding the artist, or a 28 px three-line title looking too heavy. Note anything left over for the
  hand-back.
- [ ] **Step 6:** Run `pio run -e cyd && pio run -e cyd2usb`. Expected: both SUCCESS.
- [ ] **Step 7:** Commit: `git add include/config.h src/ui/ui_now.cpp tools/sim && git commit -m "Now Playing: layout A with centred
  transport, 160 px art and shrink-to-fit titles"`.

### Task 4: Menu sheet

**Files:**
- Modify: `src/ui/ui_now.cpp`: sheet objects, `on_menu`, open/close animations, tiles, and the device line inside the sheet.
- Modify: `src/ui/ui_internal.h`: declare `void now_menu_close();`, which closes instantly with no animation.
- Modify: `src/ui/ui.cpp`: call `now_menu_close()` at the start of `ui_resume_now_playing()` and `ui_repaint()`.
- Modify: `tools/sim/render.cpp`: menu scenarios and checks.

**Interfaces:**
- Consumes: `btn_menu` / `on_menu` (Task 3), and `sim_click`, `sim_hit`, `sim_advance`, `sim_last_cmd` (Task 1).
- Produces: `now_menu_close()`.
- Behaviour, from the spec:
  - A full-screen overlay child of `scr`: black at 60% opacity, clickable (a click closes the sheet). Hidden when closed.
  - The sheet is 320×144 at y 96, `COL_SURFACE`, with radius 14 and the bottom corners hidden past the screen edge. It slides from y 240
    to y 96 in 200 ms with ease-out, and back down to close. A 32×4 grab handle sits at (144, 103).
  - Drag to close: on the sheet's PRESSING, track how far the finger has moved down. On RELEASED, close if it moved more than 40 px,
    otherwise spring back.
  - Tiles are 68×76 at y 118 and x 12/88/164/240, with `COL_SURFACE2` and radius 12. Each has an icon (`font_icons_24`) above a label
    (`font_text_12`, `COL_TEXT2`).
  - Shuffle and repeat change their tile at once: flip `pb.shuffle` / cycle `pb.repeat` Off → Context → Track → Off, recolour or re-icon
    the tile, then `net_send`. `now_update_playback` also refreshes the tiles from the server state.
  - Devices and Library call `ui_go(...)` directly, leaving the sheet open so it slides away with the screen. A
    `LV_EVENT_SCREEN_UNLOADED` handler on `scr` calls `now_menu_close()`.
  - The device line is a `font_text_12` label at y 206, x 12, reading `"Playing on <name>"` in `COL_ACCENT`, or `"No active device"`
    in `COL_TEXT2`.

- [ ] **Step 1: Write the failing checks** in `render.cpp`:
  ```text
  menu_open:            sim_click(btn_menu); sim_advance(250); render "menu" (shuffle on, repeat Track) -> sheet y == 96; the repeat tile shows ICON_REPEAT_ONE
  menu_no_device:       has_device=false; open; render; device label text == "No active device"
  menu_shuffle:         click the shuffle tile -> sim_last_cmd == Cmd::ToggleShuffle and the tile icon colour flipped before any playback update
  menu_close_overlay:   click at (160, 40) -> after sim_advance(250) the sheet is hidden
  menu_devices:         click the Devices tile -> ui_current() == Screen::Devices
  menu_reset_on_return: after menu_devices, ui_go(Screen::Now), sim_advance(300) -> the sheet is hidden; same after opening, then ui_resume_now_playing()
  ```
- [ ] **Step 2:** Run `tools/sim/sim.sh render`. Expected: exit 1, with menu FAIL lines.
- [ ] **Step 3:** Implement the sheet, `now_menu_close` and the `ui.cpp` calls.
- [ ] **Step 4:** Run `tools/sim/sim.sh render && tools/sim/sim.sh test`. Expected: both exit 0.
- [ ] **Step 5:** Open `menu.png` and `menu_no_device.png` with the Read tool and check they match the spec.
- [ ] **Step 6:** Run `pio run -e cyd && pio run -e cyd2usb`. Expected: both SUCCESS.
- [ ] **Step 7:** Update `README.md`'s "Using it" table. Replace the "Bottom bar" row with `| Bottom row | ♡ like · ⏮ ⏯ ⏭ · ⋯ menu
  (shuffle, repeat, devices, library, current device) |`. Also update the `src/ui/*` line under "How it works" if it no longer matches.
- [ ] **Step 8:** Commit: `git add src/ui README.md tools/sim && git commit -m "Now Playing: ⋯ menu sheet for shuffle, repeat, devices
  and library"`.
