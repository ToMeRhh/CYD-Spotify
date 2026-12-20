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

  // Screensaver & quiet hours. Plain ints: read by the UI task, written by the
  // network task (web page), so no locking is needed.
  String tz;                    // POSIX TZ string, e.g. "IST-2IDT,M3.4.4/26,M10.5.0"
  bool saver_enabled;
  bool saver_clock;             // clock and date on the photos (the no-photos screen always has it)
  uint16_t saver_delay_s;       // idle time before the screensaver starts
  uint16_t photo_secs;          // how long each photo stays up
  bool quiet_enabled;
  uint16_t quiet_start;         // minutes after midnight, local time
  uint16_t quiet_end;

  // Set on the device's Settings screen.
  bool flip_screen;             // turn the picture 180 degrees (USB on the left)
  bool web_enabled;             // serve the configuration web page once linked
};

// The screensaver delays on offer, in seconds.
constexpr uint16_t SAVER_DELAYS[] = {5, 15, 30, 60};
constexpr int SAVER_DELAY_COUNT = sizeof(SAVER_DELAYS) / sizeof(SAVER_DELAYS[0]);
// The offered delay closest to `s`.
uint16_t settings_snap_saver_delay(uint32_t s);

extern Settings g_settings;

void settings_load();
void settings_save_wifi(const String& ssid, const String& pass);
void settings_save_spotify_app(const String& client_id, const String& redirect_uri);
void settings_save_refresh_token(const String& token);
void settings_save_last_device(const String& id);
void settings_save_pkce_verifier(const String& v);
String settings_pkce_verifier();
void settings_save_display(bool saver_enabled, bool saver_clock, uint16_t saver_delay_s, uint16_t photo_secs, bool quiet_enabled,
                           uint16_t quiet_start, uint16_t quiet_end, const String& tz);
void settings_save_flip_screen(bool flip);
void settings_save_web_enabled(bool enabled);
void settings_factory_reset();

bool settings_get_touch_cal(uint16_t out[8]);
void settings_set_touch_cal(const uint16_t cal[8]);
void settings_clear_touch_cal();
