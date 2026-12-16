#!/usr/bin/env bash
# Builds the native renderer and tests with the host compiler (no make/cmake needed).
# LVGL comes from PlatformIO's copy, so run `pio run -e cyd` once first.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
LVGL_DIR="${LVGL_DIR:-.pio/libdeps/cyd/lvgl}"
if [ ! -f "$LVGL_DIR/lvgl.h" ]; then
  echo "LVGL not found at $LVGL_DIR: run 'pio run -e cyd' once first" >&2
  exit 1
fi
OUT=tools/sim/build
mkdir -p "$OUT/lvgl" "$OUT/app"
JOBS="$(nproc 2>/dev/null || echo 4)"
FLAGS="-O1 -g -w -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DCYD_SIM \
  -Itools/sim/shim -Iinclude -Isrc -Itools/sim -I$LVGL_DIR -I$LVGL_DIR/.."
export FLAGS OUT

# LVGL: rebuilt only when a source or lv_conf.h is newer than its object.
compile_lvgl() {
  local src="$1" obj="$OUT/lvgl/$(echo "$1" | tr '/' '_').o"
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ include/lv_conf.h -nt "$obj" ]; then
    case "$src" in
      *.c) gcc $FLAGS -std=gnu11 -c "$src" -o "$obj" ;;
      *) g++ $FLAGS -std=gnu++17 -c "$src" -o "$obj" ;;
    esac
  fi
  echo "$obj"
}
export -f compile_lvgl
find "$LVGL_DIR/src" \( -name '*.c' -o -name '*.cpp' \) | sort | xargs -P "$JOBS" -I{} bash -c 'compile_lvgl "$1" >/dev/null' _ {}
LVGL_OBJS=$(find "$OUT/lvgl" -name '*.o' | sort)

# App sources: few and cheap, so always rebuilt.
compile_app() {
  local src="$1" obj="$OUT/app/$(echo "$1" | tr '/' '_').o"
  case "$src" in
    *.c) gcc $FLAGS -std=gnu11 -c "$src" -o "$obj" ;;
    *) g++ $FLAGS -std=gnu++17 -Wall -c "$src" -o "$obj" ;;
  esac
}
export -f compile_app
rm -f "$OUT"/app/*.o
APP_SRCS="src/fonts/*.c src/model.cpp src/ui/ui.cpp src/ui/ui_now.cpp src/ui/ui_settings.cpp tools/sim/sim.cpp tools/sim/sim_stubs.cpp"
[ -f src/ui/title_fit.cpp ] && APP_SRCS="$APP_SRCS src/ui/title_fit.cpp"
ls $APP_SRCS | xargs -P "$JOBS" -I{} bash -c 'compile_app "$1"' _ {}
APP_OBJS=$(ls "$OUT"/app/*.o)

g++ $FLAGS -std=gnu++17 -Wall tools/sim/render.cpp $APP_OBJS $LVGL_OBJS -lm -o "$OUT/render"
if [ -f tools/sim/test_title_fit.cpp ]; then
  g++ $FLAGS -std=gnu++17 -Wall tools/sim/test_title_fit.cpp $APP_OBJS $LVGL_OBJS -lm -o "$OUT/title_fit_test"
fi
