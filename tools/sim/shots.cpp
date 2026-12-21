// Draws the README screenshots to tools/sim/out/shot_*.png, with every screen
// built for real and made-up music (titles, artists and cover art are invented).
// tools/readme/make_images.py turns them into docs/img/.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "sim.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"

namespace {

uint16_t art[ART_SIZE * ART_SIZE];

uint16_t rgb565(float r, float g, float b) {
  auto c = [](float v) { return v < 0 ? 0.f : v > 1 ? 1.f : v; };
  return (uint16_t)(((int)(c(r) * 31) << 11) | ((int)(c(g) * 63) << 5) | (int)(c(b) * 31));
}

// A sunset over the sea: sky gradient, a striped sun, a darker sea with glints.
void make_cover() {
  const float n = ART_SIZE;
  for (int y = 0; y < ART_SIZE; ++y)
    for (int x = 0; x < ART_SIZE; ++x) {
      float u = x / n, v = y / n, r, g, b;
      const float horizon = 0.62f;
      if (v < horizon) {
        float t = v / horizon;
        r = 0.28f + 0.70f * t, g = 0.10f + 0.38f * t, b = 0.36f - 0.10f * t;
        float dx = u - 0.5f, dy = v - 0.50f, d = sqrtf(dx * dx + dy * dy);
        bool stripe = v > 0.40f && fmodf(v * 40.f, 2.f) < (v - 0.40f) * 9.f;
        if (d < 0.24f && !stripe) r = 1.0f, g = 0.78f - 0.9f * dy, b = 0.36f;
        else if (d < 0.36f) {
          float k = (0.36f - d) / 0.12f * 0.35f;
          r += k, g += k * 0.6f;
        }
      } else {
        float t = (v - horizon) / (1 - horizon);
        r = 0.16f - 0.08f * t, g = 0.10f - 0.04f * t, b = 0.30f - 0.12f * t;
        float glint = fabsf(u - 0.5f) < 0.22f * (1 - t * 0.6f) && fmodf(v * 55.f + u * 3.f, 3.f) < 0.8f;
        if (glint) r += 0.55f, g += 0.38f, b += 0.12f;
      }
      art[y * ART_SIZE + x] = rgb565(r, g, b);
    }
}

void add(LibList& l, ItemKind k, const char* title, const char* sub) {
  LibItem& it = l.items[l.count++];
  it.kind = k;
  SCOPY(it.title, title);
  SCOPY(it.subtitle, sub);
  SCOPY(it.uri, "spotify:playlist:0000000000000000000000");
}

void add_device(const char* name, const char* type, bool active) {
  DeviceInfo& d = g_model.devices[g_model.device_count++];
  memset(&d, 0, sizeof d);
  SCOPY(d.id, name);
  SCOPY(d.name, name);
  SCOPY(d.type, type);
  d.active = active;
  d.supports_volume = true;
  d.volume = active ? 45 : -1;
}

void settle() {
  sim_advance(600);
  now_tick();  // shows the clock from sim_clock
}

}  // namespace

int main() {
  sim_init();
  sim_clock = "21:47";

  // Setup: the first screen a new display shows
  model_set_status(AppPhase::WifiSetup);
  {
    ModelGuard g;
    SCOPY(g_model.ip, "192.168.4.1");
    SCOPY(g_model.ssid, SETUP_AP_SSID);
  }
  ui_update();
  settle();
  sim_render("shot_setup");

  // Now Playing
  {
    ModelGuard g;
    SCOPY(g_model.ip, "192.168.1.42");
    SCOPY(g_model.ssid, "Home");
  }
  model_set_status(AppPhase::Ready);
  ui_update();
  settle();
  PlaybackState pb = sim_pb("Golden Hour Drive", "The Paper Lanterns", true);
  pb.liked = true;
  pb.shuffle = true;
  pb.device.supports_volume = true;
  pb.device.volume = 45;
  now_update_playback(pb);
  make_cover();
  now_update_art(art, 0x7A3A22, false);
  settle();
  sim_render("shot_now");

  // Menu sheet
  sim_tap(288, 210);
  settle();
  sim_render("shot_menu");
  now_menu_close();

  // Library
  {
    ModelGuard g;
    LibList& l = g_model.lib[(int)LibTab::ForYou];
    memset(&l, 0, sizeof l);
    add(l, ItemKind::Liked, "Liked Songs", "312 songs");
    add(l, ItemKind::TopMix, "On Repeat Mix", "Your most played, shuffled");
    add(l, ItemKind::Section, "Recently played", "");
    add(l, ItemKind::Playlist, "Sunday Morning Coffee", "Playlist");
    add(l, ItemKind::Album, "Neon Coastline", "The Paper Lanterns");
    add(l, ItemKind::Artist, "Marlow & the Tides", "Artist");
    l.loaded_at = 1;
  }
  ui_go(Screen::Library);
  settle();
  lib_update(0);
  settle();
  sim_render("shot_library");

  // Devices
  {
    ModelGuard g;
    g_model.device_count = 0;
    add_device("Living room", "Speaker", true);
    add_device("Studio laptop", "Computer", false);
    add_device("Kitchen", "CastAudio", false);
    add_device("Pixel phone", "Smartphone", false);
  }
  ui_go(Screen::Now);
  settle();
  ui_go(Screen::Devices);
  settle();
  dev_update();
  dev_update_volume(pb);
  settle();
  sim_render("shot_devices");

  // Settings
  ui_go(Screen::Now);
  settle();
  ui_go(Screen::Settings);
  settle();
  sim_render("shot_settings");

  ui_go(Screen::Now);
  settle();
  sim_render("shot_now_final");
  printf("shots: done\n");
  return 0;
}
