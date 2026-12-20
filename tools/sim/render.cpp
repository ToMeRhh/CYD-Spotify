// Renders the Now Playing screen in a set of scenarios to tools/sim/out/*.png
// and checks the layout against the design. Exit code 1 if any check fails.
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "sim.h"
#include "ui/title_fit.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"

namespace {

uint16_t art[ART_SIZE * ART_SIZE];
char why[256];

#define FAILF(sc, ...) (snprintf(why, sizeof why, __VA_ARGS__), sim_fail(sc, why))

void show(const char* name, const PlaybackState& pb, bool with_art) {
  now_update_playback(pb);
  if (with_art) {
    for (int y = 0; y < ART_SIZE; ++y)
      for (int x = 0; x < ART_SIZE; ++x)
        art[y * ART_SIZE + x] = (uint16_t)(((31 - x * 31 / ART_SIZE) << 11) | ((y * 63 / ART_SIZE) << 5) | 12);
    now_update_art(art, 0x3A2A18, false);
  } else {
    now_update_art(nullptr, 0, true);
  }
  sim_advance(500);  // let the art fade-in and the background tint finish
  now_tick();        // picks up sim_clock
  sim_render(name);
}

lv_area_t box(lv_obj_t* o) {
  lv_area_t a = {0, 0, -1, -1};
  if (o) lv_obj_get_coords(o, &a);
  return a;
}

bool visible(lv_obj_t* o) { return o && !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }

// A circle button of `size` centred at (cx, cy), within 2 px.
void check_button(const char* sc, const char* what, lv_obj_t* o, int cx, int cy, int size) {
  if (!o) return (void)FAILF(sc, "%s missing", what);
  lv_area_t a = box(o);
  int w = lv_area_get_width(&a), h = lv_area_get_height(&a);
  int mx = (a.x1 + a.x2 + 1) / 2, my = (a.y1 + a.y2 + 1) / 2;
  if (abs(w - size) > 2 || abs(h - size) > 2 || abs(mx - cx) > 2 || abs(my - cy) > 2)
    FAILF(sc, "%s is %dx%d at centre (%d,%d), want %dx%d at (%d,%d)", what, w, h, mx, my, size, size, cx, cy);
}

void check_layout(const char* sc) {
  NowWidgets w = now_widgets();
  lv_area_t a = box(w.art);
  if (a.x1 != 8 || a.y1 != 8 || lv_area_get_width(&a) != 160 || lv_area_get_height(&a) != 160)
    FAILF(sc, "art at (%d,%d) %dx%d, want (8,8) 160x160", a.x1, a.y1, lv_area_get_width(&a), lv_area_get_height(&a));
  check_button(sc, "like", w.like, 32, 210, 48);
  check_button(sc, "prev", w.prev, 104, 210, 52);
  check_button(sc, "play", w.play, 160, 210, 56);
  check_button(sc, "next", w.next, 216, 210, 52);
  check_button(sc, "menu", w.menu, 288, 210, 48);
}

// The whole main title is on screen (wrapped, never cut) and nothing in the column overlaps.
void check_title(const char* sc, const char* full_title, int want_font) {
  NowWidgets w = now_widgets();
  TitleParts tp;
  title_split(full_title, &tp);
  const char* shown = lv_label_get_text(w.title);
  if (strcmp(shown, tp.main)) FAILF(sc, "title shows \"%s\", want \"%s\"", shown, tp.main);
  if (lv_label_get_long_mode(w.title) != LV_LABEL_LONG_MODE_WRAP)
    FAILF(sc, "title long mode %d, want WRAP", (int)lv_label_get_long_mode(w.title));
  const lv_font_t* f = lv_obj_get_style_text_font(w.title, LV_PART_MAIN);
  if (want_font >= 0 && f != TITLE_FONTS[want_font]) FAILF(sc, "title font is not ladder step %d", want_font);
  if (tp.suffix[0]) {
    if (!visible(w.suffix) || strcmp(lv_label_get_text(w.suffix), tp.suffix))
      FAILF(sc, "suffix should show \"%s\"", tp.suffix);
  } else if (visible(w.suffix)) {
    FAILF(sc, "suffix shown but there is none");
  }
}

void check_column(const char* sc) {
  NowWidgets w = now_widgets();
  lv_area_t t = box(w.title), ar = box(w.artist), tm = box(w.time);
  if (t.x1 < 180 || t.x2 > 312) FAILF(sc, "title spans x %d..%d, want within 180..312", t.x1, t.x2);
  if (visible(w.suffix)) {
    lv_area_t s = box(w.suffix);
    if (t.y2 >= s.y1) FAILF(sc, "title bottom %d overlaps suffix top %d", t.y2, s.y1);
    if (s.y2 >= ar.y1) FAILF(sc, "suffix bottom %d overlaps artist top %d", s.y2, ar.y1);
  } else if (t.y2 >= ar.y1) {
    FAILF(sc, "title bottom %d overlaps artist top %d", t.y2, ar.y1);
  }
  if (ar.y2 >= tm.y1) FAILF(sc, "artist bottom %d overlaps time row top %d", ar.y2, tm.y1);
  if (tm.y1 != 150) FAILF(sc, "time row at y %d, want 150", tm.y1);
}

// The clock top-right of the column: hidden while the time is unknown (title at the top),
// else showing `want`, right-aligned to x 312, with the title below it.
void check_clock(const char* sc, const char* want) {
  NowWidgets w = now_widgets();
  if (!w.clock) return (void)FAILF(sc, "clock missing");
  lv_area_t t = box(w.title);
  if (!want) {
    if (visible(w.clock)) FAILF(sc, "clock shown while the time is unknown");
    if (t.y1 != 8) FAILF(sc, "title top %d with no clock, want 8", t.y1);
    return;
  }
  if (!visible(w.clock)) return (void)FAILF(sc, "clock hidden, want \"%s\"", want);
  if (strcmp(lv_label_get_text(w.clock), want)) FAILF(sc, "clock shows \"%s\", want \"%s\"", lv_label_get_text(w.clock), want);
  lv_area_t c = box(w.clock);
  if (c.x2 < 309 || c.x2 > 311) FAILF(sc, "clock right edge %d, want 309..311", c.x2);
  if (c.y1 < 5 || c.y1 > 9) FAILF(sc, "clock top %d, want 5..9", c.y1);
  if (t.y1 <= c.y2) FAILF(sc, "title top %d overlaps clock bottom %d", t.y1, c.y2);
}

void check_hits(const char* sc) {
  NowWidgets w = now_widgets();
  if (sim_hit(160, 178) != w.play) FAILF(sc, "a tap at (160,178) should hit play");
  lv_obj_t* h = sim_hit(100, 165);
  if (!h || (h != w.seek && h != w.seek_hit)) FAILF(sc, "a tap at (100,165) should hit the seek bar");
  if (sim_hit(32, 210) != w.like) FAILF(sc, "a tap at (32,210) should hit like");
}

bool sheet_open() {
  NowWidgets w = now_widgets();
  return visible(w.sheet) && visible(w.overlay) && box(w.sheet).y1 == 96;
}
bool sheet_closed() {
  NowWidgets w = now_widgets();
  return w.sheet && !visible(w.sheet) && !visible(w.overlay);
}
lv_obj_t* tile_icon(lv_obj_t* tile) { return tile ? lv_obj_get_child(tile, 0) : nullptr; }
void open_menu() {
  sim_tap(288, 210);
  sim_advance(250);
}
void tap_center(lv_obj_t* o) {
  lv_area_t a = box(o);
  sim_tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
}

void menu_checks() {
  NowWidgets w = now_widgets();
  if (!w.sheet || !w.overlay || !w.tile_shuffle || !w.tile_repeat || !w.tile_devices || !w.tile_library ||
      !w.sheet_device)
    return (void)sim_fail("menu", "menu widgets missing");

  // menu_open: shuffle on, repeat one
  PlaybackState pb = sim_pb("Californication", "Red Hot Chili Peppers", true);
  pb.shuffle = true;
  pb.repeat = RepeatMode::Track;
  show("menu_closed", pb, true);
  if (!sheet_closed()) sim_fail("menu_open", "sheet should start closed");
  open_menu();
  if (!sheet_open()) FAILF("menu_open", "sheet not open at y 96 (y %d)", (int)box(w.sheet).y1);
  sim_render("menu");
  if (strcmp(lv_label_get_text(tile_icon(w.tile_repeat)), ICON_REPEAT_ONE))
    sim_fail("menu_open", "repeat tile should show repeat-one");
  if (!lv_color_eq(lv_obj_get_style_text_color(tile_icon(w.tile_shuffle), LV_PART_MAIN), COL_ACCENT))
    sim_fail("menu_open", "shuffle tile should be accent when shuffle is on");
  if (strcmp(lv_label_get_text(w.sheet_device), "Playing on Living room"))
    FAILF("menu_open", "device line is \"%s\"", lv_label_get_text(w.sheet_device));

  // menu_shuffle: the tile flips at once and the command goes out
  int before = sim_cmd_count;
  tap_center(w.tile_shuffle);
  if (sim_cmd_count != before + 1 || sim_last_cmd != Cmd::ToggleShuffle)
    sim_fail("menu_shuffle", "tapping shuffle should send ToggleShuffle");
  if (!lv_color_eq(lv_obj_get_style_text_color(tile_icon(w.tile_shuffle), LV_PART_MAIN), COL_TEXT))
    sim_fail("menu_shuffle", "shuffle tile should turn off at once");
  if (!sheet_open()) sim_fail("menu_shuffle", "sheet should stay open");

  // menu_repeat: Track -> Off
  tap_center(w.tile_repeat);
  if (sim_last_cmd != Cmd::CycleRepeat) sim_fail("menu_repeat", "tapping repeat should send CycleRepeat");
  if (strcmp(lv_label_get_text(tile_icon(w.tile_repeat)), ICON_REPEAT) ||
      !lv_color_eq(lv_obj_get_style_text_color(tile_icon(w.tile_repeat), LV_PART_MAIN), COL_TEXT))
    sim_fail("menu_repeat", "repeat tile should show repeat, off, after repeat-one");

  // menu_close_overlay
  sim_tap(160, 40);
  sim_advance(250);
  if (!sheet_closed()) sim_fail("menu_close_overlay", "tapping the dimmed area should close the sheet");

  // menu_drag_close
  open_menu();
  sim_drag(160, 110, 160, 200);
  sim_advance(250);
  if (!sheet_closed()) sim_fail("menu_drag_close", "dragging the sheet down should close it");
  open_menu();
  sim_drag(160, 110, 160, 125);
  sim_advance(250);
  if (!sheet_open()) sim_fail("menu_drag_close", "a short drag should spring back open");

  // menu_drag_from_tile: a dismiss drag that starts on a tile closes the sheet and presses nothing
  sim_drag(126, 156, 126, 235);
  sim_advance(250);
  if (!sheet_closed()) sim_fail("menu_drag_from_tile", "dragging down from a tile should close the sheet");
  if (sim_last_cmd != Cmd::CycleRepeat || sim_cmd_count != before + 2)
    sim_fail("menu_drag_from_tile", "dragging from the repeat tile must not send a command");
  open_menu();
  sim_drag(198, 156, 198, 235);
  sim_advance(300);
  if (ui_current() != Screen::Now) sim_fail("menu_drag_from_tile", "dragging from the Devices tile must not switch screens");
  if (!sheet_closed()) sim_fail("menu_drag_from_tile", "dragging down from the Devices tile should close the sheet");
  open_menu();

  // menu_interrupted_leave: back to Now while the slide to Devices is still running
  tap_center(w.tile_devices);
  sim_advance(80);
  ui_go(Screen::Now);
  sim_advance(300);
  if (!sheet_closed()) sim_fail("menu_interrupted_leave", "sheet should be closed after an interrupted screen change");
  open_menu();

  // menu_devices, then menu_reset_on_return
  tap_center(w.tile_devices);
  sim_advance(300);
  if (ui_current() != Screen::Devices) sim_fail("menu_devices", "Devices tile should open the Devices screen");
  ui_go(Screen::Now);
  sim_advance(300);
  if (!sheet_closed()) sim_fail("menu_reset_on_return", "sheet should be closed after coming back from Devices");
  open_menu();
  tap_center(w.tile_library);
  sim_advance(300);
  if (ui_current() != Screen::Library) sim_fail("menu_library", "Library tile should open the Library screen");
  ui_go(Screen::Now);
  sim_advance(300);
  open_menu();
  ui_resume_now_playing();  // what the screensaver calls on its way out
  sim_advance(20);
  if (!sheet_closed()) sim_fail("menu_reset_on_return", "ui_resume_now_playing should close the sheet");
  open_menu();
  ui_repaint();
  sim_advance(20);
  if (!sheet_closed()) sim_fail("menu_reset_on_return", "ui_repaint should close the sheet");

  // menu_settings: the gear sits in the bottom-right corner and opens Settings
  open_menu();
  check_button("menu_settings", "gear", w.sheet_settings, 294, 214, 36);
  if (box(w.sheet_device).x2 >= box(w.sheet_settings).x1)
    sim_fail("menu_settings", "device line runs under the gear");
  tap_center(w.sheet_settings);
  sim_advance(300);
  if (ui_current() != Screen::Settings) sim_fail("menu_settings", "gear should open the Settings screen");
  ui_go(Screen::Now);
  sim_advance(300);
  if (!sheet_closed()) sim_fail("menu_settings", "sheet should be closed after coming back from Settings");
  open_menu();
  sim_drag(294, 214, 294, 239);
  sim_advance(300);
  if (ui_current() != Screen::Now) sim_fail("menu_settings", "a drag from the gear must not open Settings");
  now_menu_close();

  // menu_no_device
  PlaybackState nd = sim_pb("Yellow", "Coldplay", false);
  nd.has_device = false;
  show("menu_no_device_closed", nd, true);
  open_menu();
  sim_render("menu_no_device");
  if (strcmp(lv_label_get_text(w.sheet_device), "No active device"))
    FAILF("menu_no_device", "device line is \"%s\"", lv_label_get_text(w.sheet_device));
  now_menu_close();
}

void settings_checks() {
  {
    ModelGuard g;
    SCOPY(g_model.ip, "192.168.1.57");
    SCOPY(g_model.ssid, "HomeNet");
  }
  sim_flipped = false;
  sim_web_on = true;
  if (ui_current() != Screen::Now) sim_fail("settings", "should start from Now Playing");
  ui_go(Screen::Settings);
  sim_advance(300);
  sim_render("settings");
  SettingsWidgets s = set_widgets();
  if (strcmp(lv_label_get_text(s.ip), "192.168.1.57")) FAILF("settings", "IP shows \"%s\"", lv_label_get_text(s.ip));
  if (strcmp(lv_label_get_text(s.web_sub), "On at http://192.168.1.57"))
    FAILF("settings", "web line shows \"%s\"", lv_label_get_text(s.web_sub));
  if (lv_obj_has_state(s.sw_flip, LV_STATE_CHECKED) || !lv_obj_has_state(s.sw_web, LV_STATE_CHECKED))
    sim_fail("settings", "switches should show flip off, web on");

  // settings_flip: a tap anywhere on the row toggles it
  tap_center(s.row_flip);
  if (!sim_flipped || !lv_obj_has_state(s.sw_flip, LV_STATE_CHECKED)) sim_fail("settings_flip", "tap should flip the screen");
  tap_center(s.sw_flip);
  if (sim_flipped) sim_fail("settings_flip", "a tap on the switch itself should flip back");

  // settings_web
  tap_center(s.row_web);
  if (sim_web_on || strcmp(lv_label_get_text(s.web_sub), "Off")) sim_fail("settings_web", "tap should turn the web page off");
  sim_advance(100);
  sim_render("settings_web_off");
  tap_center(s.row_web);
  if (!sim_web_on) sim_fail("settings_web", "second tap should turn it back on");

  // settings_reopen: the screen shows the stored values each time it opens
  ui_go(Screen::Now);
  sim_advance(300);
  sim_flipped = true;
  sim_web_on = false;
  ui_go(Screen::Settings);
  sim_advance(300);
  if (!lv_obj_has_state(s.sw_flip, LV_STATE_CHECKED) || lv_obj_has_state(s.sw_web, LV_STATE_CHECKED))
    sim_fail("settings_reopen", "switches should follow the stored values");
  lv_obj_t* back = sim_hit(24, 24);
  if (!back) sim_fail("settings_back", "no back button");
  sim_tap(24, 24);
  sim_advance(300);
  if (ui_current() != Screen::Now) sim_fail("settings_back", "back should return to Now Playing");
}

struct Case { const char* name; const char* title; const char* artist; int font; };

}  // namespace

int main() {
  sim_init();

  PlaybackState idle;
  memset(&idle, 0, sizeof idle);
  idle.has_device = false;
  show("idle", idle, false);
  check_layout("idle");
  check_column("idle");
  check_clock("idle", nullptr);

  static const Case cases[] = {
      {"yellow", "Yellow", "Coldplay", 0},
      {"californication", "Californication", "Red Hot Chili Peppers", 3},
      {"bohemian", "Bohemian Rhapsody", "Queen", -1},
      {"dontstop", "Don't Stop Me Now - Remastered 2011", "Queen", -1},
      {"smells", "Smells Like Teen Spirit", "Nirvana", -1},
      {"feat", "Señorita (feat. Camila Cabello)", "Shawn Mendes", -1},
      {"hebrew", "שיר לשלום - גרסה חיה", "להקת הנח\"ל", -1},
  };
  for (const Case& c : cases) {
    show(c.name, sim_pb(c.title, c.artist, true), true);
    check_title(c.name, c.title, c.font);
    check_column(c.name);
    check_clock(c.name, nullptr);
  }
  check_layout("yellow");
  check_hits("yellow");

  // NTP sets the clock while a track is up: the clock appears and the column moves down once.
  show("clock_appears", sim_pb("Yellow", "Coldplay", true), true);
  check_clock("clock_appears_before", nullptr);
  sim_clock = "21:47";
  now_tick();
  sim_render("clock_appears");
  check_clock("clock_appears", "21:47");
  check_column("clock_appears");

  // With the clock up, every title still fits whole.
  for (const Case& c : cases) {
    char name[48];
    snprintf(name, sizeof name, "%s_clock", c.name);
    show(name, sim_pb(c.title, c.artist, true), true);
    check_title(name, c.title, -1);
    check_column(name);
    check_clock(name, "21:47");
  }
  show("idle_clock", idle, false);
  check_clock("idle_clock", "21:47");
  check_column("idle_clock");
  sim_clock = nullptr;

  {
    char longt[160] = "";
    for (int i = 0; i < 10; ++i) strcat(longt, "Wonderwalled ");
    strcat(longt, "and a podcast episode");
    show("long120", sim_pb(longt, "Some Podcast", true), true);
    check_column("long120");
  }

  PlaybackState pl = sim_pb("Paused and liked", "Test Artist", false);
  pl.liked = true;
  show("paused_liked", pl, true);

  menu_checks();
  settings_checks();

  int f = sim_failures();
  printf(f ? "render: %d check(s) failed\n" : "render: all checks passed\n", f);
  return f ? 1 : 0;
}
