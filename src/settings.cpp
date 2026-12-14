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
  prefs.end();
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
