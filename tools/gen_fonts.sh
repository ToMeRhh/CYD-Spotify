#!/usr/bin/env bash
# Regenerates the LVGL font sources in src/fonts/.
# The generated .c files are committed, so you only need this if you change
# glyph ranges, sizes or icons. Requires Node.js (npx), curl + unzip, and Python with Pillow
# (for the screensaver clock's fonts).
# The fonts' licences are in licenses/: update them there if you change a font or its version.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CACHE="$ROOT/tools/.fonts"
OUT="$ROOT/src/fonts"
mkdir -p "$CACHE" "$OUT"
cd "$CACHE"
# Relative to $CACHE, so the command line recorded in each file has no local path.
REL_OUT="../../src/fonts"

if [ ! -f Inter-Regular.ttf ]; then
  curl -sSL -o inter.zip https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
  unzip -o -j -q inter.zip extras/ttf/Inter-Regular.ttf extras/ttf/Inter-Medium.ttf extras/ttf/Inter-SemiBold.ttf
  rm inter.zip
fi
[ -f NotoSansHebrew.ttf ] || curl -sSL -o NotoSansHebrew.ttf \
  "https://github.com/google/fonts/raw/main/ofl/notosanshebrew/NotoSansHebrew%5Bwdth,wght%5D.ttf"
[ -f MaterialIconsRound.otf ] || curl -sSL -o MaterialIconsRound.otf \
  https://github.com/google/material-design-icons/raw/master/font/MaterialIconsRound-Regular.otf

# Latin + Latin-1 + Latin Extended-A + common punctuation; Hebrew as a fallback.
LATIN="0x20-0x7E,0xA0-0x17F,0x2010-0x2027,0x2030-0x203A,0x20AC"
HEBREW="0x5D0-0x5EA,0x5F0-0x5F4"
# Material Icons Round code points used by the UI (see src/ui/theme.h).
ICONS="0xe037,0xe034,0xe044,0xe045,0xe043,0xe040,0xe041,0xe87d,0xe87e,0xe5c4,0xe030,0xe32d,0xe1b1,0xe050,0xe04d,0xe32c,0xe30a,0xe333,0xe32e,0xe63e,0xe5ca,0xe019,0xe7fd,0xe405,0xe889,0xe1b8,0xe307,0xe03d,0xe5d3,0xe8b8,0xe1c1,0xe894"

conv() { npx -y lv_font_conv@1.5.3 --bpp 4 --format lvgl --no-compress --lv-include lvgl.h "$@"; }

text_font() { # name weight-file size
  conv --font "$2" -r "$LATIN" --font NotoSansHebrew.ttf -r "$HEBREW" --size "$3" -o "$REL_OUT/$1.c"
  echo "  $1"
}
icon_font() { # name size
  conv --font MaterialIconsRound.otf -r "$ICONS" --size "$2" -o "$REL_OUT/$1.c"
  echo "  $1"
}

echo "Generating fonts into $OUT"
text_font font_text_12    Inter-Medium.ttf   12
text_font font_text_14    Inter-Regular.ttf  14
text_font font_text_14b   Inter-SemiBold.ttf 14
text_font font_text_17b   Inter-SemiBold.ttf 17
text_font font_text_20b   Inter-SemiBold.ttf 20
text_font font_text_24b   Inter-SemiBold.ttf 24
text_font font_text_28b   Inter-SemiBold.ttf 28
icon_font font_icons_18 18
icon_font font_icons_24 24
icon_font font_icons_32 32
python3 "$ROOT/tools/gen_clock_font.py" Inter-SemiBold.ttf "$REL_OUT/font_clock.h" 64
python3 "$ROOT/tools/gen_clock_font.py" Inter-SemiBold.ttf "$REL_OUT/font_clock_date.h" 14 --name font_clock_date --chars ascii
echo "Done."
