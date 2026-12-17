# Third-party licences

The fonts in [`src/fonts/`](../src/fonts) are bitmap conversions (made by [`tools/gen_fonts.sh`](../tools/gen_fonts.sh)
with [lv_font_conv](https://github.com/lvgl/lv_font_conv)) of these fonts, which keep their own licences:

| Font | Used in | Licence |
|---|---|---|
| [Inter](https://rsms.me/inter/) 4.1, © 2016 The Inter Project Authors | `font_text_*.c` | [SIL Open Font License 1.1](Inter-OFL-1.1.txt) |
| [Noto Sans Hebrew](https://fonts.google.com/noto/specimen/Noto+Sans+Hebrew), © 2022 The Noto Project Authors | `font_text_*.c` (Hebrew glyphs) | [SIL Open Font License 1.1](NotoSansHebrew-OFL-1.1.txt) |
| [Material Icons Round](https://github.com/google/material-design-icons), © Google | `font_icons_*.c` | [Apache License 2.0](MaterialIcons-Apache-2.0.txt) |

The screensaver clock's font (`src/fonts/font_clock.h`, made by [`tools/gen_clock_font.py`](../tools/gen_clock_font.py))
is also converted from Inter.

[`Arduino-ESP32-LGPL-2.1.txt`](Arduino-ESP32-LGPL-2.1.txt) is the licence of Arduino-ESP32, which is built into the firmware.
It's kept here because PlatformIO's copy of Arduino-ESP32 doesn't include it.

The rest of CYD-Spotify is MIT licensed (see [`LICENSE`](../LICENSE)). The firmware also contains ESP-IDF, LVGL, LovyanGFX,
ArduinoJson and others, under their own licences. [`tools/collect_licenses.py`](../tools/collect_licenses.py) gathers
their licence texts from a build into the `THIRD-PARTY-LICENSES.txt` attached to each release.
