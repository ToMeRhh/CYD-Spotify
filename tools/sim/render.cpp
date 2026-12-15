// Renders the Now Playing screen in a set of scenarios to tools/sim/out/*.png
// and checks the layout against the design. Exit code 1 if any check fails.
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "sim.h"
#include "ui/title_fit.h"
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

void check_hits(const char* sc) {
  NowWidgets w = now_widgets();
  if (sim_hit(160, 178) != w.play) FAILF(sc, "a tap at (160,178) should hit play");
  lv_obj_t* h = sim_hit(100, 165);
  if (!h || (h != w.seek && h != w.seek_hit)) FAILF(sc, "a tap at (100,165) should hit the seek bar");
  if (sim_hit(32, 210) != w.like) FAILF(sc, "a tap at (32,210) should hit like");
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
  }
  check_layout("yellow");
  check_hits("yellow");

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

  int f = sim_failures();
  printf(f ? "render: %d check(s) failed\n" : "render: all checks passed\n", f);
  return f ? 1 : 0;
}
