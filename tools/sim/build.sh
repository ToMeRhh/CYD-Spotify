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
APP_SRCS="src/fonts/*.c src/model.cpp src/ui/ui.cpp src/ui/ui_now.cpp src/ui/ui_settings.cpp \
  src/ui/ui_library.cpp src/ui/ui_devices.cpp src/ui/ui_setup.cpp \
  tools/sim/sim.cpp tools/sim/sim_stubs.cpp tools/sim/sim_screens_stub.cpp"
[ -f src/ui/title_fit.cpp ] && APP_SRCS="$APP_SRCS src/ui/title_fit.cpp"
[ -f src/clock_format.cpp ] && APP_SRCS="$APP_SRCS src/clock_format.cpp"
ls $APP_SRCS | xargs -P "$JOBS" -I{} bash -c 'compile_app "$1"' _ {}
APP_OBJS=$(ls "$OUT"/app/*.o)

# render and the tests check Now Playing and Settings with empty stand-ins for
# the other screens; shots builds every screen for the README images.
STUB_OBJ="$OUT/app/tools_sim_sim_screens_stub.cpp.o"
COMMON_OBJS=$(ls "$OUT"/app/*.o | grep -v -e sim_screens_stub -e ui_library -e ui_devices -e ui_setup)
SCREEN_OBJS=$(ls "$OUT"/app/*.o | grep -e ui_library -e ui_devices -e ui_setup)
g++ $FLAGS -std=gnu++17 -Wall tools/sim/render.cpp $COMMON_OBJS $STUB_OBJ $LVGL_OBJS -lm -o "$OUT/render"
if [ -f tools/sim/test_title_fit.cpp ]; then
  g++ $FLAGS -std=gnu++17 -Wall tools/sim/test_title_fit.cpp $COMMON_OBJS $STUB_OBJ $LVGL_OBJS -lm -o "$OUT/title_fit_test"
fi
g++ $FLAGS -std=gnu++17 -Wall tools/sim/test_clock_format.cpp src/clock_format.cpp -o "$OUT/clock_format_test"
g++ $FLAGS -std=gnu++17 -Wall tools/sim/shots.cpp $COMMON_OBJS $SCREEN_OBJS $LVGL_OBJS -lm -o "$OUT/shots"
