#pragma once
#include <Arduino.h>

// Persistent configuration stored in NVS.
struct Settings {
  String wifi_ssid;
  String wifi_pass;
  String client_id;
  String redirect_uri;
  String refresh_token;
  String last_device_id;
};

extern Settings g_settings;

void settings_load();
void settings_save_wifi(const String& ssid, const String& pass);
void settings_save_spotify_app(const String& client_id, const String& redirect_uri);
void settings_save_refresh_token(const String& token);
void settings_save_last_device(const String& id);
void settings_save_pkce_verifier(const String& v);
String settings_pkce_verifier();
void settings_factory_reset();

bool settings_get_touch_cal(uint16_t out[8]);
void settings_set_touch_cal(const uint16_t cal[8]);
void settings_clear_touch_cal();
