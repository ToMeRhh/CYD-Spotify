#include "settings.h"

#include <Preferences.h>

#include "config.h"

Settings g_settings;

namespace {
Preferences prefs;
constexpr const char* NS = "cydspot";

void put(const char* key, const String& v) {
  prefs.begin(NS, false);
  if (prefs.getString(key, "") != v) prefs.putString(key, v);
  prefs.end();
}
}  // namespace

void settings_load() {
  prefs.begin(NS, true);
  g_settings.wifi_ssid = prefs.getString("ssid", "");
  g_settings.wifi_pass = prefs.getString("pass", "");
  g_settings.client_id = prefs.getString("client_id", "");
  g_settings.redirect_uri = prefs.getString("redirect", DEFAULT_REDIRECT_URI);
  g_settings.refresh_token = prefs.getString("refresh", "");
  g_settings.last_device_id = prefs.getString("last_dev", "");
  g_settings.tz = prefs.getString("tz", "UTC0");
  g_settings.saver_enabled = prefs.getBool("saver_on", true);
  g_settings.saver_clock = prefs.getBool("saver_clock", true);
  g_settings.saver_delay_s = settings_snap_saver_delay(prefs.getUShort("saver_delay", 30));
  g_settings.photo_secs = prefs.getUShort("photo_secs", 20);
  g_settings.quiet_enabled = prefs.getBool("quiet_on", false);
  g_settings.quiet_start = prefs.getUShort("quiet_from", 23 * 60);
  g_settings.quiet_end = prefs.getUShort("quiet_to", 7 * 60);
  g_settings.flip_screen = prefs.getBool("flip", false);
  g_settings.web_enabled = prefs.getBool("web_on", true);
  prefs.end();
  if (g_settings.tz.isEmpty()) g_settings.tz = "UTC0";
  if (g_settings.redirect_uri.isEmpty()) g_settings.redirect_uri = DEFAULT_REDIRECT_URI;
}

void settings_save_wifi(const String& ssid, const String& pass) {
  g_settings.wifi_ssid = ssid;
  g_settings.wifi_pass = pass;
  put("ssid", ssid);
  put("pass", pass);
}

void settings_save_spotify_app(const String& client_id, const String& redirect_uri) {
  if (client_id != g_settings.client_id) {
    // A different app invalidates the stored token.
    settings_save_refresh_token("");
  }
  g_settings.client_id = client_id;
  g_settings.redirect_uri = redirect_uri.isEmpty() ? String(DEFAULT_REDIRECT_URI) : redirect_uri;
  put("client_id", g_settings.client_id);
  put("redirect", g_settings.redirect_uri);
}

void settings_save_refresh_token(const String& token) {
  if (token == g_settings.refresh_token) return;
  g_settings.refresh_token = token;
  put("refresh", token);
}

void settings_save_last_device(const String& id) {
  if (id.isEmpty() || id == g_settings.last_device_id) return;
  g_settings.last_device_id = id;
  put("last_dev", id);
}

void settings_save_display(bool saver_enabled, bool saver_clock, uint16_t saver_delay_s, uint16_t photo_secs, bool quiet_enabled,
                           uint16_t quiet_start, uint16_t quiet_end, const String& tz) {
  g_settings.saver_enabled = saver_enabled;
  g_settings.saver_clock = saver_clock;
  g_settings.saver_delay_s = settings_snap_saver_delay(saver_delay_s);
  g_settings.photo_secs = constrain(photo_secs, 3, 3600);
  g_settings.quiet_enabled = quiet_enabled;
  g_settings.quiet_start = quiet_start % (24 * 60);
  g_settings.quiet_end = quiet_end % (24 * 60);
  if (tz.length()) g_settings.tz = tz;
  prefs.begin(NS, false);
  prefs.putBool("saver_on", g_settings.saver_enabled);
  prefs.putBool("saver_clock", g_settings.saver_clock);
  prefs.putUShort("saver_delay", g_settings.saver_delay_s);
  prefs.putUShort("photo_secs", g_settings.photo_secs);
  prefs.putBool("quiet_on", g_settings.quiet_enabled);
  prefs.putUShort("quiet_from", g_settings.quiet_start);
  prefs.putUShort("quiet_to", g_settings.quiet_end);
  prefs.putString("tz", g_settings.tz);
  prefs.end();
}

uint16_t settings_snap_saver_delay(uint32_t s) {
  uint16_t best = SAVER_DELAYS[0];
  for (uint16_t d : SAVER_DELAYS)
    if ((d > s ? d - s : s - d) < (best > s ? best - s : s - best)) best = d;
  return best;
}

// Written from the UI task while the network task may be using `prefs`, so
// these use their own handle.
void settings_save_flip_screen(bool flip) {
  g_settings.flip_screen = flip;
  Preferences p;
  p.begin(NS, false);
  p.putBool("flip", flip);
  p.end();
}

void settings_save_web_enabled(bool enabled) {
  g_settings.web_enabled = enabled;
  Preferences p;
  p.begin(NS, false);
  p.putBool("web_on", enabled);
  p.end();
}

void settings_save_pkce_verifier(const String& v) { put("pkce", v); }

String settings_pkce_verifier() {
  prefs.begin(NS, true);
  String v = prefs.getString("pkce", "");
  prefs.end();
  return v;
}

void settings_factory_reset() {
  prefs.begin(NS, false);
  prefs.clear();
  prefs.end();
  settings_load();
}

bool settings_get_touch_cal(uint16_t out[8]) {
  prefs.begin(NS, true);
  size_t n = prefs.getBytes("touchcal", out, sizeof(uint16_t) * 8);
  prefs.end();
  return n == sizeof(uint16_t) * 8;
}

void settings_set_touch_cal(const uint16_t cal[8]) {
  prefs.begin(NS, false);
  prefs.putBytes("touchcal", cal, sizeof(uint16_t) * 8);
  prefs.end();
}

void settings_clear_touch_cal() {
  prefs.begin(NS, false);
  prefs.remove("touchcal");
  prefs.end();
}
