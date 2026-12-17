#include "screensaver.h"

#include <Arduino.h>
#include <FS.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include <time.h>

#include <algorithm>
#include <vector>

#include "clock.h"
#include "config.h"
#include "display.h"
#include "model.h"
#include "photos.h"
#include "settings.h"
#include "ui/ui.h"

namespace {

enum class Mode : uint8_t { Off, Photos, Dark };
enum class Indicator : uint8_t { None, Art, Equalizer };

constexpr uint8_t BRIGHTNESS_SAVER = 210;
constexpr int MAX_DECODE_TRIES = 3;     // per photo change (e.g. SD card pulled)
constexpr int THUMB = 64;           // album art thumbnail edge
constexpr int CARD_PAD = 6;
constexpr int EQ_BAR_W = 4, EQ_GAP = 3;
constexpr int EQ_W = 4 * EQ_BAR_W + 3 * EQ_GAP;  // four bars
constexpr int ART_CARD_H = THUMB + 2 * CARD_PAD;
constexpr int ART_CARD_W = ART_CARD_H + EQ_W + CARD_PAD;  // thumbnail, then the bars
constexpr int EQ_CARD = 44;
constexpr int MARGIN = 10;
constexpr uint16_t CARD_COLOR = 0x0841;  // near-black
constexpr uint16_t EQ_COLOR = 0x1EEC;    // Spotify-ish green in RGB565
constexpr uint32_t ART_WAIT_MS = 10000;  // how long the old cover stays up while the next one loads

volatile bool s_active = false;
Mode mode = Mode::Off;

// Slideshow
std::vector<String> order;
size_t next_index = 0;
uint32_t list_version = 0;
String current_photo;  // "" = clock fallback
uint32_t next_change = 0;

// Music indicator
Indicator shown = Indicator::None;
const uint16_t* shown_art = nullptr;  // nullptr while the old thumbnail waits for a new cover
uint32_t art_wait_since = 0;           // 0 = not waiting (see wanted_indicator)
int ind_x = 0, ind_y = 0;
uint32_t next_eq_frame = 0;
uint8_t eq_level[4] = {6, 14, 10, 18};
uint16_t* thumb = nullptr;  // THUMB*THUMB, allocated only while the screensaver runs
bool panel_asleep = false;

uint32_t next_quiet_check = 0;
bool quiet_cached = false;

lgfx::LGFX_Device& gfx() { return display_gfx(); }

// Streams a photo from the file system into the JPEG decoder.
struct FileWrapper : public lgfx::DataWrapper {
  explicit FileWrapper(fs::File& f) : file(f) { need_transaction = false; }
  int read(uint8_t* buf, uint32_t len) override { return file.read(buf, len); }
  void skip(int32_t offset) override { file.seek(offset, fs::SeekCur); }
  bool seek(uint32_t offset) override { return file.seek(offset); }
  void close() override { file.close(); }
  int32_t tell() override { return file.position(); }
  fs::File& file;
};

void fade_to(uint8_t target) {
  int b = gfx().getBrightness();
  int step = target > b ? 15 : -15;
  while (b != target) {
    b += step;
    if ((step > 0 && b > target) || (step < 0 && b < target)) b = target;
    gfx().setBrightness(b);
    delay(8);
  }
}

bool draw_photo(const String& name) {
  fs::FS* fs = photos_fs();
  if (!fs) return false;
  PhotoLock lock;  // a delete from the web page waits until we're done
  fs::File f = fs->open(photos_path(name), "r");
  if (!f) return false;
  FileWrapper w(f);
  gfx().fillScreen(TFT_BLACK);
  // Scale 0 = fit inside the screen, so a photo that didn't come from the web
  // page still decodes quickly (TJpgDec's 1/2..1/8 modes). x/y is the top-left
  // of the box to fit into; the datum centres the picture inside that box.
  bool ok = gfx().drawJpg(&w, 0, 0, SCREEN_W, SCREEN_H, 0, 0, 0.0f, 0.0f, lgfx::middle_center);
  f.close();
  return ok;
}

void draw_clock() {
  gfx().fillScreen(TFT_BLACK);
  String t = clock_text();
  if (t.isEmpty()) return;
  // Drift to a new random spot every time so nothing stays lit in one place.
  gfx().setFont(&fonts::FreeSansBold24pt7b);
  gfx().setTextSize(1.4f);
  gfx().setTextDatum(lgfx::middle_center);
  gfx().setTextColor(lgfx::color565(150, 150, 158));
  int w = gfx().textWidth(t.c_str()), h = gfx().fontHeight();
  int x = random(w / 2 + MARGIN, SCREEN_W - w / 2 - MARGIN);
  int y = random(h / 2 + MARGIN, SCREEN_H - h / 2 - MARGIN);
  gfx().drawString(t.c_str(), x, y);
  gfx().setTextSize(1);
}

// Always the bottom-right corner: an LCD doesn't burn in, and a fixed spot is
// where the eye learns to look.
void place_indicator(int w, int h) {
  ind_x = SCREEN_W - w - MARGIN;
  ind_y = SCREEN_H - h - MARGIN;
}

void panel_wake() {
  if (!panel_asleep) return;
  gfx().wakeup();
  delay(120);  // ILI9341/ST7789 need time after Sleep Out before the next commands
  panel_asleep = false;
}

void build_thumb(const uint16_t* art) {
  // Box-filter ART_SIZE -> THUMB, then round the corners into the card colour.
  for (int oy = 0; oy < THUMB; ++oy) {
    int sy0 = oy * ART_SIZE / THUMB, sy1 = max(sy0 + 1, (oy + 1) * ART_SIZE / THUMB);
    for (int ox = 0; ox < THUMB; ++ox) {
      int sx0 = ox * ART_SIZE / THUMB, sx1 = max(sx0 + 1, (ox + 1) * ART_SIZE / THUMB);
      uint32_t r = 0, g = 0, b = 0, n = 0;
      for (int sy = sy0; sy < sy1; ++sy)
        for (int sx = sx0; sx < sx1; ++sx) {
          uint16_t c = art[sy * ART_SIZE + sx];
          r += c >> 11, g += (c >> 5) & 63, b += c & 31, n++;
        }
      thumb[oy * THUMB + ox] = ((r / n) << 11) | ((g / n) << 5) | (b / n);
    }
  }
  constexpr int R = 8;
  for (int y = 0; y < R; ++y)
    for (int x = 0; x < R; ++x) {
      int dx = R - x, dy = R - y;
      if (dx * dx + dy * dy <= R * R) continue;
      thumb[y * THUMB + x] = CARD_COLOR;
      thumb[y * THUMB + (THUMB - 1 - x)] = CARD_COLOR;
      thumb[(THUMB - 1 - y) * THUMB + x] = CARD_COLOR;
      thumb[(THUMB - 1 - y) * THUMB + (THUMB - 1 - x)] = CARD_COLOR;
    }
}

// Four bars that wander smoothly towards random targets: the "playing" cue.
// Drawn in the card at the indicator's current size.
void draw_eq_frame() {
  for (auto& lv : eq_level) {
    int target = random(4, 27);
    lv = (lv + target) / 2;
  }
  constexpr int maxh = 26;
  int x0, base;
  if (shown == Indicator::Art) {
    x0 = ind_x + ART_CARD_H;  // right of the thumbnail, bottom-aligned with it
    base = ind_y + CARD_PAD + THUMB;
  } else {
    x0 = ind_x + (EQ_CARD - EQ_W) / 2;
    base = ind_y + (EQ_CARD + maxh) / 2;
  }
  gfx().startWrite();
  gfx().fillRect(x0, base - maxh, EQ_W, maxh, CARD_COLOR);
  for (int i = 0; i < 4; ++i)
    gfx().fillRect(x0 + i * (EQ_BAR_W + EQ_GAP), base - eq_level[i], EQ_BAR_W, eq_level[i], EQ_COLOR);
  gfx().endWrite();
}

// `art` nullptr keeps the thumbnail already built (the previous track's cover).
void draw_art_indicator(const uint16_t* art) {
  if (!thumb) return;
  if (art) build_thumb(art);
  gfx().fillRoundRect(ind_x, ind_y, ART_CARD_W, ART_CARD_H, 12, CARD_COLOR);
  gfx().pushImage(ind_x + CARD_PAD, ind_y + CARD_PAD, THUMB, THUMB, (lgfx::rgb565_t*)thumb);
  draw_eq_frame();
}

void draw_eq_indicator() {
  gfx().fillRoundRect(ind_x, ind_y, EQ_CARD, EQ_CARD, 12, CARD_COLOR);
  draw_eq_frame();
}

// Between tracks the UI lets go of the one art buffer while the next cover
// downloads (see fetch_art in net.cpp), so ui_now_art() is nullptr for a moment.
// Meanwhile the old thumbnail stays up (Art with *art nullptr): the cover then
// changes once, in place, instead of the whole screen being repainted for the
// equalizer and again for the new cover.
Indicator wanted_indicator(const uint16_t** art) {
  *art = thumb ? ui_now_art() : nullptr;  // no thumbnail memory: fall back to the equalizer
  if (!ui_now_playing()) {
    art_wait_since = 0;
    return Indicator::None;
  }
  if (*art) {
    art_wait_since = 0;
    return Indicator::Art;
  }
  if (thumb && shown == Indicator::Art) {
    if (!art_wait_since) art_wait_since = millis() | 1;
    if (millis() - art_wait_since < ART_WAIT_MS) return Indicator::Art;
  }
  return Indicator::Equalizer;
}

// Re-reads the photo list after an upload or delete. Returns true if what's on
// screen should change now: the shown photo was deleted, or the first photo
// arrived while the clock was showing.
bool refresh_order() {
  if (list_version == photos_version()) return false;
  list_version = photos_version();
  order = photos_list();
  for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[esp_random() % i]);
  next_index = 0;
  if (current_photo.isEmpty()) return !order.empty();
  return std::find(order.begin(), order.end(), current_photo) == order.end();
}

// Draws the background (photo or clock) plus the indicator, with a backlight fade.
void render(bool advance) {
  refresh_order();
  fade_to(0);
  bool drawn = false;
  if (advance) {
    current_photo = "";
    size_t max_tries = min<size_t>(order.size(), MAX_DECODE_TRIES);
    for (size_t tries = 0; tries < max_tries && !drawn; ++tries) {
      const String& name = order[next_index++ % order.size()];
      drawn = draw_photo(name);
      if (drawn) current_photo = name;
    }
  } else if (current_photo.length()) {
    drawn = draw_photo(current_photo);
  }
  if (!drawn) {
    current_photo = "";
    draw_clock();
  }

  const uint16_t* art;
  shown = wanted_indicator(&art);
  shown_art = art;
  if (shown == Indicator::Art) {
    place_indicator(ART_CARD_W, ART_CARD_H);
    draw_art_indicator(art);
  } else if (shown == Indicator::Equalizer) {
    place_indicator(EQ_CARD, EQ_CARD);
    draw_eq_indicator();
  }
  fade_to(BRIGHTNESS_SAVER);
  uint32_t hold = g_settings.photo_secs * 1000UL;
  if (current_photo.isEmpty()) {
    // Clock fallback: move it right after the minute changes.
    time_t now = time(nullptr);
    hold = clock_valid() ? (60 - now % 60) * 1000UL + 200 : 10000UL;
  }
  next_change = millis() + hold;
}

void update_indicator() {
  const uint16_t* art;
  Indicator want = wanted_indicator(&art);
  if (want == shown && (want != Indicator::Art || art == shown_art)) {
    if (shown != Indicator::None && (int32_t)(millis() - next_eq_frame) >= 0) {
      next_eq_frame = millis() + 110;
      draw_eq_frame();
    }
    return;
  }
  if (want == Indicator::Art && shown == Indicator::Art) {
    // New track: replace the thumbnail in place once its cover is there. The
    // cover always comes back in the same buffer, so shown_art goes to nullptr
    // while waiting: that's how the new one is told apart from the old one.
    shown_art = art;
    if (art) draw_art_indicator(art);
    return;
  }
  // Indicator appears, disappears or changes size: repaint the current photo.
  render(false);
}

void enter_photos() {
  mode = Mode::Photos;
  s_active = true;
  display_set_dimmed(false, false);  // clear the flag without flashing the LVGL screen
  if (!thumb) thumb = (uint16_t*)malloc(THUMB * THUMB * sizeof(uint16_t));
  panel_wake();
  render(true);
}

void enter_dark() {
  bool was_active = s_active;
  mode = Mode::Dark;
  s_active = true;
  if (was_active) fade_to(0);
  gfx().setBrightness(0);
  gfx().fillScreen(TFT_BLACK);
  gfx().sleep();  // panel off too; backlight is already off
  panel_asleep = true;
  current_photo = "";
  shown = Indicator::None;
}

// `to_now_playing` is false when the app left the Ready state (e.g. the Spotify
// link was revoked): then the UI is already on its way to the setup screen.
void exit_saver(bool to_now_playing) {
  panel_wake();
  mode = Mode::Off;
  s_active = false;
  free(thumb);
  thumb = nullptr;
  shown = Indicator::None;
  art_wait_since = 0;
  display_swallow_touch();  // the waking tap must not press a button
  if (to_now_playing) ui_resume_now_playing();
  else ui_repaint();
  lv_refr_now(nullptr);  // paint the UI while the backlight still shows the photo dimly
  display_note_activity();
  display_set_dimmed(false, false);
  display_set_brightness(BRIGHTNESS_ON);
}

bool in_quiet_hours() {
  if ((int32_t)(millis() - next_quiet_check) >= 0) {
    next_quiet_check = millis() + 1000;
    quiet_cached = clock_in_quiet_hours();
  }
  return quiet_cached;
}

}  // namespace

bool saver_active() { return s_active; }

void saver_loop() {
  clock_poll();
  bool ready = g_model.phase == AppPhase::Ready;
  bool quiet = in_quiet_hours();
  if (mode != Mode::Off && display_touched()) {
    // A tap wakes the screen fully, at night too.
    exit_saver(ready);
    return;
  }

  uint32_t idle = display_idle_ms();
  // The same idle time leads to the slideshow by day and to a dark screen
  // during quiet hours.
  uint32_t saver_delay = g_settings.saver_delay_s * 1000UL;

  switch (mode) {
    case Mode::Off:
      // Quiet hours apply in every state once the clock is set (so not in the setup hotspot,
      // where NTP hasn't run, but while reconnecting or waiting for a re-link);
      // the slideshow and dimming only once the app is running normally.
      if (quiet && idle >= saver_delay) {
        enter_dark();
      } else if (ready && !quiet && g_settings.saver_enabled && idle >= saver_delay) {
        enter_photos();
      } else if (ready && !g_settings.saver_enabled && !ui_now_playing() && idle >= DIM_AFTER_MS) {
        display_set_dimmed(true);
      }
      break;

    case Mode::Photos:
      if (!ready) {
        exit_saver(false);
      } else if (quiet) {
        enter_dark();
      } else if (!g_settings.saver_enabled) {
        exit_saver(true);
      } else if (refresh_order() || (int32_t)(millis() - next_change) >= 0) {
        // Also right away when the photo on screen was deleted from the web page.
        render(true);
      } else {
        update_indicator();
      }
      break;

    case Mode::Dark:
      if (!quiet) {
        // Quiet hours are over: back to the slideshow (or the normal screen).
        if (ready && g_settings.saver_enabled) enter_photos();
        else exit_saver(ready);
      }
      break;
  }
}
