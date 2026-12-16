#include "net.h"

#include <ESPmDNS.h>
#include <WiFi.h>

#include "art.h"
#include "clock.h"
#include "display.h"
#include "https_client.h"
#include "mem_report.h"
#include "portal.h"
#include "screensaver.h"
#include "settings.h"
#include "spotify.h"

namespace {

QueueHandle_t s_queue;

// Local copy of the last published playback state (net task only).
PlaybackState cur;
String user_id;
uint32_t next_poll = 0;
uint32_t restart_at = 0;
bool linked_flag = false;
bool preload_library = false;  // load "For you" right after the first poll
String last_art_url;      // art currently published (or given up on)
String art_attempt_url;   // art being retried
uint8_t art_failures = 0;
uint32_t art_retry_at = 0;
uint32_t last_poll_error_toast = 0;
String liked_checked_uri;  // item whose liked state we've been trying to read
uint8_t liked_tries = 0;
uint32_t wifi_retry_at = 0;  // retrying the saved network while the setup hotspot is up

// After a command we trust our optimistic value for a moment, because Spotify's
// state endpoint lags behind player commands.
struct Holds {
  uint32_t playing, shuffle, repeat, volume, liked, progress;
} holds;

bool held(uint32_t until) { return until && (int32_t)(until - millis()) > 0; }
uint32_t hold_for(uint32_t ms) { return millis() + ms; }

void poll_soon(uint32_t ms) {
  uint32_t t = millis() + ms;
  if (!next_poll || (int32_t)(t - next_poll) < 0) next_poll = t;
}

void publish_playback() {
  ModelGuard g;
  g_model.pb = cur;
  g_model.v_playback++;
}

// ---------------------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------------------

void start_setup_ap(const char* why) {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);  // STA half scans for networks and retries the saved one
  WiFi.softAP(SETUP_AP_SSID);
  delay(200);
  {
    ModelGuard g;
    SCOPY(g_model.ip, WiFi.softAPIP().toString().c_str());
    SCOPY(g_model.ssid, SETUP_AP_SSID);
  }
  portal_begin(true);
  model_set_status(AppPhase::WifiSetup, why);
}

bool connect_sta() {
  {
    ModelGuard g;
    SCOPY(g_model.ssid, g_settings.wifi_ssid.c_str());
  }
  model_set_status(AppPhase::Connecting);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(DEVICE_HOSTNAME);
  WiFi.setSleep(false);  // lower latency for player commands
  WiFi.setAutoReconnect(true);
  WiFi.begin(g_settings.wifi_ssid.c_str(), g_settings.wifi_pass.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 25000) delay(100);
  if (WiFi.status() != WL_CONNECTED) return false;
  {
    ModelGuard g;
    SCOPY(g_model.ip, WiFi.localIP().toString().c_str());
  }
  MDNS.begin(DEVICE_HOSTNAME);
  MDNS.addService("http", "tcp", 80);
  clock_begin();  // NTP, for quiet hours and the screensaver clock
  return true;
}

// ---------------------------------------------------------------------------
// Spotify session
// ---------------------------------------------------------------------------

void go_need_link(const char* msg) {
  mem_mark("link");
  model_set_status(AppPhase::NeedLink, msg);
}

void go_ready() {
  String name, id;
  if (spotify::fetch_me(name, id)) {
    user_id = id;
    ModelGuard g;
    SCOPY(g_model.user_name, name.c_str());
  }
  model_set_status(AppPhase::Ready);
  mem_mark("ready");
  next_poll = millis();
  preload_library = true;
}

void start_session() {
  if (g_settings.client_id.isEmpty() || !spotify::has_refresh_token()) {
    go_need_link(nullptr);
    return;
  }
  for (int attempt = 0;; ++attempt) {
    bool revoked = false;
    if (spotify::ensure_token(&revoked)) {
      go_ready();
      return;
    }
    if (revoked) {
      spotify::unlink();
      go_need_link("Spotify access expired \xE2\x80\x94 please link again.");
      return;
    }
    model_set_status(AppPhase::Connecting, "Can't reach Spotify, retrying\xE2\x80\xA6");
    for (int i = 0; i < 50; ++i) {  // keep the portal responsive while waiting
      portal_loop();
      delay(100);
    }
  }
}

// ---------------------------------------------------------------------------
// Polling
// ---------------------------------------------------------------------------

void publish_art_clear() {
  ModelGuard g;
  g_model.art_pending = nullptr;
  g_model.art_clear_pending = true;
  g_model.v_art++;
}

void art_failed(const char* url) {
  // Never leave the previous track's cover under a new title.
  publish_art_clear();
  if (++art_failures >= 3) {
    last_art_url = url;  // give up on this image
  } else {
    art_retry_at = millis() + 5000UL * art_failures * art_failures;
  }
}

void fetch_art(const char* url) {
  if (art_attempt_url != url) {
    art_attempt_url = url;
    art_failures = 0;
    art_retry_at = 0;
  }
  if (art_retry_at && (int32_t)(millis() - art_retry_at) < 0) return;
  art_retry_at = 0;
  if (!*url) {
    last_art_url = url;
    publish_art_clear();
    return;
  }
  if (!art_buffer()) {
    // First cover: 45 KB in one piece only exists with no TLS session open.
    spotify::close_connections();
    if (!art_buffer()) {
      art_failed(url);
      return;
    }
    Serial.printf("[art] buffer reserved, free %u/%u KB\n", (unsigned)(mem_free() / 1024),
                  (unsigned)(mem_largest() / 1024));
  }
  // There is one art buffer (see art.h) and the UI may be showing it: ask the
  // UI to let go of it, and only write into it once it has.
  publish_art_clear();
  bool held = true;
  for (int i = 0; i < 50 && held; ++i) {
    {
      ModelGuard g;
      held = g_model.art_on_screen;
    }
    if (held) delay(10);
  }
  if (held) {
    art_retry_at = millis() + 1000;  // UI busy; not the image's fault
    return;
  }
  uint32_t color = 0;
  if (!spotify::fetch_art(url, &color)) {
    Serial.printf("[art] failed, free %u/%u KB\n", (unsigned)(mem_free() / 1024), (unsigned)(mem_largest() / 1024));
    art_failed(url);
    return;
  }
  last_art_url = url;
  ModelGuard g;
  g_model.art_pending = art_buffer();
  g_model.art_color_pending = color;
  g_model.art_clear_pending = false;
  g_model.v_art++;
  mem_mark("art");
}

void handle_unauthorized() {
  spotify::unlink();
  go_need_link("Spotify access was revoked \xE2\x80\x94 please link again.");
}

void poll() {
  PlaybackState st;
  int status = spotify::fetch_playback(st);
  uint32_t interval = (display_is_dimmed() || saver_active()) ? POLL_IDLE_MS : POLL_ACTIVE_MS;
  if (status == 401) {
    handle_unauthorized();
    return;
  }
  if (status != 200 && status != 204) {
    next_poll = millis() + (status == 429 ? 10000 : 5000);
    // Surface persistent API errors (e.g. 403 for an account not added to a
    // development-mode app), at most once a minute.
    if (status >= 400 && status != 429 &&
        (!last_poll_error_toast || millis() - last_poll_error_toast > 60000)) {
      last_poll_error_toast = millis();
      const String& e = spotify::last_error();
      model_toast("Spotify: %s", e.length() ? e.c_str() : String(status).c_str());
    }
    return;
  }

  bool item_changed = strcmp(st.item_uri, cur.item_uri) != 0;
  if (held(holds.playing)) st.playing = cur.playing;
  if (held(holds.shuffle)) st.shuffle = cur.shuffle;
  if (held(holds.repeat)) st.repeat = cur.repeat;
  if (held(holds.volume)) st.device.volume = cur.device.volume;
  if (!item_changed && held(holds.progress)) {
    st.progress_ms = cur.progress_ms + (cur.playing ? millis() - cur.stamp_ms : 0);
  }
  if (!item_changed) {
    st.liked = cur.liked;
    st.liked_known = cur.liked_known;
  }
  cur = st;
  publish_playback();

  if (cur.has_device) settings_save_last_device(cur.device.id);

  if (liked_checked_uri != cur.item_uri) {
    liked_checked_uri = cur.item_uri;
    liked_tries = 0;
  }
  if (cur.has_item && !cur.is_episode && !cur.liked_known && !held(holds.liked) && liked_tries < 3) {
    liked_tries++;
    bool liked;
    if (spotify::check_liked(cur.item_uri, liked)) {
      cur.liked = liked;
      cur.liked_known = true;
      publish_playback();
    }
  }
  if (last_art_url != cur.art_url) fetch_art(cur.art_url);

  if (preload_library) {
    // Warm up the "For you" list once Now Playing is on screen.
    preload_library = false;
    net_send(Cmd::LoadLibrary, (int)LibTab::ForYou);
  }

  next_poll = millis() + interval;
  if (cur.playing && cur.duration_ms) {
    uint32_t elapsed = cur.progress_ms + (millis() - cur.stamp_ms);
    if (cur.duration_ms > elapsed) {
      uint32_t remaining = cur.duration_ms - elapsed;
      if (remaining + 600 < interval) next_poll = millis() + remaining + 600;
    }
  }
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

bool is_device_error(const spotify::Result& r) {
  return r.status == 404 && (r.reason == "NO_ACTIVE_DEVICE" || r.error.indexOf("evice") >= 0 || r.error.isEmpty());
}

void toast_error(const spotify::Result& r, const char* what) {
  if (is_device_error(r)) {
    model_toast("No active Spotify device");
  } else if (r.status == 429) {
    model_toast("Spotify is busy \xE2\x80\x94 try again in a moment");
  } else if (r.status < 0) {
    model_toast("Network error");
  } else if (r.status == 403 && r.error.indexOf("remium") >= 0) {
    model_toast("Spotify Premium is required");
  } else if (r.error.length()) {
    model_toast("%s", r.error.c_str());
  } else {
    model_toast("%s failed (%d)", what, r.status);
  }
}

// Finds a device to play on when nothing is active.
String pick_device() {
  DeviceInfo devs[MAX_DEVICES];
  uint8_t n = 0;
  spotify::fetch_devices(devs, MAX_DEVICES, n);
  const DeviceInfo* pick = nullptr;
  for (int i = 0; i < n; ++i)
    if (devs[i].active) pick = &devs[i];
  if (!pick)
    for (int i = 0; i < n; ++i)
      if (g_settings.last_device_id == devs[i].id && !devs[i].restricted) pick = &devs[i];
  if (!pick)
    for (int i = 0; i < n; ++i)
      if (!devs[i].restricted) {
        pick = &devs[i];
        break;
      }
  return pick ? String(pick->id) : String();
}

String device_query(const String& id) { return id.length() ? "?device_id=" + id : String(); }

// Starts playback with the given body, finding a device if needed.
spotify::Result play_with_body(const String& body) {
  String dev = cur.has_device ? String(cur.device.id) : g_settings.last_device_id;
  spotify::Result r = spotify::call("PUT", "/me/player/play" + device_query(dev), body);
  if (is_device_error(r)) {
    String other = pick_device();
    if (other.isEmpty()) {
      r.error = "";
      model_toast("No Spotify devices online \xE2\x80\x94 open Spotify on a phone or speaker");
      r.status = 0;
      return r;
    }
    r = spotify::call("PUT", "/me/player/play" + device_query(other), body);
    if (r.ok()) settings_save_last_device(other);
  }
  return r;
}

void set_shuffle(bool on) {
  spotify::Result r = spotify::call("PUT", String("/me/player/shuffle?state=") + (on ? "true" : "false"));
  if (r.ok()) {
    cur.shuffle = on;
    holds.shuffle = hold_for(2500);
  }
}

void cmd_play_pause(bool want_play) {
  spotify::Result r;
  if (!want_play) {
    r = spotify::call("PUT", "/me/player/pause");
  } else if (cur.has_device) {
    r = spotify::call("PUT", "/me/player/play");
  } else {
    // Nothing active: wake the last used device and resume there.
    String dev = pick_device();
    if (dev.isEmpty()) {
      model_toast("No Spotify devices online \xE2\x80\x94 open Spotify on a phone or speaker");
      return;
    }
    r = spotify::call("PUT", "/me/player", "{\"device_ids\":[\"" + dev + "\"],\"play\":true}");
  }
  if (!r.ok()) {
    toast_error(r, want_play ? "Play" : "Pause");
    poll_soon(200);
    return;
  }
  // Freeze progress at its interpolated value and flip the state.
  uint32_t now = millis();
  if (cur.playing) cur.progress_ms += now - cur.stamp_ms;
  cur.stamp_ms = now;
  cur.playing = want_play;
  holds.playing = hold_for(2500);
  holds.progress = hold_for(2500);
  publish_playback();
  poll_soon(1200);
}

void cmd_skip(bool next) {
  spotify::Result r = spotify::call("POST", next ? "/me/player/next" : "/me/player/previous");
  if (!r.ok()) {
    toast_error(r, next ? "Next" : "Previous");
    return;
  }
  poll_soon(450);
}

void cmd_seek(int32_t ms) {
  spotify::Result r = spotify::call("PUT", "/me/player/seek?position_ms=" + String(max<int32_t>(ms, 0)));
  if (!r.ok()) {
    toast_error(r, "Seek");
    return;
  }
  cur.progress_ms = ms;
  cur.stamp_ms = millis();
  holds.progress = hold_for(2000);
  publish_playback();
  poll_soon(1200);
}

void cmd_volume(int32_t v) {
  v = constrain(v, 0, 100);
  spotify::Result r = spotify::call("PUT", "/me/player/volume?volume_percent=" + String(v));
  if (!r.ok()) {
    toast_error(r, "Volume");
    return;
  }
  cur.device.volume = v;
  holds.volume = hold_for(3000);
  publish_playback();
}

void cmd_shuffle() {
  bool on = !cur.shuffle;
  spotify::Result r = spotify::call("PUT", String("/me/player/shuffle?state=") + (on ? "true" : "false"));
  if (!r.ok()) {
    toast_error(r, "Shuffle");
    return;
  }
  cur.shuffle = on;
  holds.shuffle = hold_for(3000);
  publish_playback();
}

void cmd_repeat() {
  RepeatMode next = cur.repeat == RepeatMode::Off       ? RepeatMode::Context
                    : cur.repeat == RepeatMode::Context ? RepeatMode::Track
                                                        : RepeatMode::Off;
  const char* s = next == RepeatMode::Context ? "context" : next == RepeatMode::Track ? "track" : "off";
  spotify::Result r = spotify::call("PUT", String("/me/player/repeat?state=") + s);
  if (!r.ok()) {
    toast_error(r, "Repeat");
    return;
  }
  cur.repeat = next;
  holds.repeat = hold_for(3000);
  publish_playback();
}

void cmd_like() {
  if (!cur.has_item || cur.is_episode) return;
  bool like = !cur.liked;
  spotify::Result r = spotify::call(like ? "PUT" : "DELETE", "/me/library?uris=" + url_encode(cur.item_uri));
  if (!r.ok()) {
    toast_error(r, "Like");
    return;
  }
  cur.liked = like;
  cur.liked_known = true;
  holds.liked = hold_for(3000);
  publish_playback();
  model_toast(like ? "Added to Liked Songs" : "Removed from Liked Songs");
}

void cmd_play_item(ItemKind kind, const char* uri) {
  spotify::Result r;
  bool shuffle = false;
  if (kind == ItemKind::Liked) {
    shuffle = true;
    bool done = false;
    if (user_id.length()) {
      r = play_with_body("{\"context_uri\":\"spotify:user:" + user_id + ":collection\"}");
      done = r.ok() || r.status == 0 || r.status == 429;
    }
    if (!done) {
      // Fallback: play the 50 most recently liked tracks.
      String uris;
      if (!spotify::liked_track_uris(uris, 50)) {
        model_toast("Couldn't load your Liked Songs");
        return;
      }
      r = play_with_body("{\"uris\":" + uris + "}");
      shuffle = false;  // already shuffled locally
    }
  } else if (kind == ItemKind::TopMix) {
    String uris;
    if (!spotify::top_track_uris(uris, 50)) {
      model_toast("Not enough listening history yet");
      return;
    }
    r = play_with_body("{\"uris\":" + uris + "}");
  } else {
    r = play_with_body(String("{\"context_uri\":\"") + uri + "\"}");
  }
  if (r.status == 0) return;  // already reported
  if (!r.ok()) {
    toast_error(r, "Play");
    return;
  }
  if (shuffle) set_shuffle(true);
  cur.playing = true;
  holds.playing = hold_for(2000);
  publish_playback();
  poll_soon(900);
}

void cmd_load_library(LibTab tab, bool force) {
  int t = (int)tab;
  {
    ModelGuard g;
    LibList& l = g_model.lib[t];
    if (!force && l.loaded_at && !l.error && millis() - l.loaded_at < 5 * 60 * 1000UL) return;
    l.loading = true;
    g_model.v_lib[t]++;
  }
  LibList* tmp = (LibList*)calloc(1, sizeof(LibList));
  if (!tmp) {
    ModelGuard g;
    g_model.lib[t].loading = false;
    g_model.lib[t].error = true;
    g_model.v_lib[t]++;
    return;
  }
  bool ok = false;
  if (tab == LibTab::ForYou) {
    // Playlist names are used to label recently played playlists.
    LibList* pl = (LibList*)calloc(1, sizeof(LibList));
    if (pl && spotify::load_playlists(*pl)) {
      pl->loaded_at = millis();
      ModelGuard g;
      g_model.lib[(int)LibTab::Playlists] = *pl;
      g_model.v_lib[(int)LibTab::Playlists]++;
    }
    ok = spotify::load_for_you(*tmp, pl);
    free(pl);
  } else if (tab == LibTab::Playlists) {
    ok = spotify::load_playlists(*tmp);
  } else {
    ok = spotify::load_albums(*tmp);
  }
  {
    ModelGuard g;
    LibList& l = g_model.lib[t];
    if (ok) {
      l = *tmp;
      l.loaded_at = millis();
    }
    l.loading = false;
    l.error = !ok;
    g_model.v_lib[t]++;
  }
  free(tmp);
  mem_mark("library");
}

void cmd_load_devices() {
  {
    ModelGuard g;
    g_model.devices_loading = true;
    g_model.v_devices++;
  }
  DeviceInfo devs[MAX_DEVICES];
  uint8_t n = 0;
  int st = spotify::fetch_devices(devs, MAX_DEVICES, n);
  ModelGuard g;
  if (st >= 200 && st < 300) {
    memcpy(g_model.devices, devs, sizeof(DeviceInfo) * n);
    g_model.device_count = n;
  }
  g_model.devices_loading = false;
  g_model.v_devices++;
}

void cmd_transfer(const char* id) {
  String body = String("{\"device_ids\":[\"") + id + "\"],\"play\":true}";
  spotify::Result r = spotify::call("PUT", "/me/player", body);
  if (!r.ok()) {
    toast_error(r, "Transfer");
    return;
  }
  settings_save_last_device(id);
  poll_soon(1000);
  delay(600);
  cmd_load_devices();
}

// Player commands are what the user is waiting on; the rest are background work.
bool is_player_cmd(Cmd c) {
  return c != Cmd::LoadLibrary && c != Cmd::LoadDevices && c != Cmd::Refresh;
}

void handle(const Command& c);
bool in_player_cmd = false;

void run_command(const Command& c) {
  bool was = in_player_cmd;
  in_player_cmd = is_player_cmd(c.cmd);
  uint32_t t0 = millis();
  handle(c);
  Serial.printf("[cmd] %d waited %u ms, took %u ms\n", (int)c.cmd, (unsigned)(t0 - c.sent_ms), (unsigned)(millis() - t0));
  in_player_cmd = was;
}

// Only the last of these matters, so repeated taps that queued up while a
// request was slow collapse into one request.
bool last_wins(Cmd c) { return c == Cmd::PlayPause || c == Cmd::Volume || c == Cmd::Seek; }

// Runs everything queued: button presses first (what the user is waiting on),
// then background work, checking for new presses between background jobs.
// With players_only, background work is put back in the queue for later.
// Never called from inside a request: nesting requests overflowed the stack.
void process_queue(bool players_only) {
  if (in_player_cmd || !s_queue) return;
  // Static to spare the net task's stack; the nested call uses the other row.
  static Command bufs[2][16];
  Command* q = bufs[players_only ? 1 : 0];
  int n = 0;
  while (n < 16 && xQueueReceive(s_queue, &q[n], 0) == pdTRUE) ++n;
  for (int i = 0; i < n; ++i) {
    if (!is_player_cmd(q[i].cmd)) continue;
    bool superseded = false;
    for (int j = i + 1; j < n && !superseded; ++j) superseded = last_wins(q[i].cmd) && q[j].cmd == q[i].cmd;
    if (superseded) Serial.printf("[cmd] %d skipped, a newer one is queued\n", (int)q[i].cmd);
    else run_command(q[i]);
  }
  for (int i = 0; i < n; ++i) {
    if (is_player_cmd(q[i].cmd)) continue;
    if (players_only) {
      xQueueSend(s_queue, &q[i], 0);
    } else {
      run_command(q[i]);
      process_queue(true);
    }
  }
}

void handle(const Command& c) {
  if (g_model.phase != AppPhase::Ready) return;
  switch (c.cmd) {
    case Cmd::PlayPause: cmd_play_pause(c.arg != 0); break;
    case Cmd::Next: cmd_skip(true); break;
    case Cmd::Previous: cmd_skip(false); break;
    case Cmd::Seek: cmd_seek(c.arg); break;
    case Cmd::Volume: cmd_volume(c.arg); break;
    case Cmd::ToggleShuffle: cmd_shuffle(); break;
    case Cmd::CycleRepeat: cmd_repeat(); break;
    case Cmd::ToggleLike: cmd_like(); break;
    case Cmd::PlayItem: cmd_play_item((ItemKind)c.arg, c.str); break;
    case Cmd::LoadLibrary: cmd_load_library((LibTab)c.arg, c.arg2 != 0); break;
    case Cmd::LoadDevices: cmd_load_devices(); break;
    case Cmd::Transfer: cmd_transfer(c.str); break;
    case Cmd::Refresh: next_poll = millis(); break;
  }
  if (g_model.phase == AppPhase::Ready && spotify::rate_limited_until() == 0) {
    // A 401 inside a command means the refresh token was revoked.
    bool revoked = false;
    if (!spotify::ensure_token(&revoked) && revoked) handle_unauthorized();
  }
}

void net_task(void*) {
  if (g_settings.wifi_ssid.isEmpty()) {
    start_setup_ap(nullptr);
  } else if (!connect_sta()) {
    String why = "Couldn't join \"" + g_settings.wifi_ssid + "\"";
    start_setup_ap(why.c_str());
  } else {
    portal_begin(false);
    start_session();
  }

  bool was_connected = true;
  for (;;) {
    portal_loop();
    if (restart_at && (int32_t)(millis() - restart_at) > 0) ESP.restart();

    if (linked_flag) {
      linked_flag = false;
      go_ready();
    }

    // Saved network unreachable at boot (e.g. power cut, router still starting):
    // keep the setup hotspot up but retry the saved network every minute.
    if (g_model.phase == AppPhase::WifiSetup && g_settings.wifi_ssid.length()) {
      if (WiFi.status() == WL_CONNECTED) {
        log_i("saved Wi-Fi is back, restarting");
        ESP.restart();
      }
      if (!wifi_retry_at) wifi_retry_at = millis() + 60000;
      if ((int32_t)(millis() - wifi_retry_at) >= 0) {
        wifi_retry_at = millis() + 60000;
        // Don't disturb someone who is using the setup page right now.
        if (WiFi.softAPgetStationNum() == 0) WiFi.begin(g_settings.wifi_ssid.c_str(), g_settings.wifi_pass.c_str());
      }
    }

    Command c;
    if (xQueuePeek(s_queue, &c, pdMS_TO_TICKS(15)) == pdTRUE) process_queue(false);

    if (g_model.phase == AppPhase::Ready) {
      bool connected = WiFi.status() == WL_CONNECTED;
      if (connected != was_connected) {
        was_connected = connected;
        spotify::close_connections();  // sockets didn't survive the drop
        if (!connected) model_toast("Wi-Fi lost \xE2\x80\x94 reconnecting\xE2\x80\xA6");
        else poll_soon(0);
      }
      if (connected && next_poll && (int32_t)(millis() - next_poll) >= 0) {
        process_queue(true);
        next_poll = 0;
        uint32_t t0 = millis();
        poll();
        Serial.printf("[poll] %u ms, Wi-Fi %d dBm\n", (unsigned)(millis() - t0), (int)WiFi.RSSI());
        if (!next_poll) next_poll = millis() + POLL_ACTIVE_MS;
      }
    }
  }
}

}  // namespace

void net_send(Cmd cmd, int32_t arg, const char* str, int32_t arg2) {
  if (!s_queue) return;
  Command c{};
  c.cmd = cmd;
  c.arg = arg;
  c.arg2 = arg2;
  if (str) SCOPY(c.str, str);
  c.sent_ms = millis();
  if (xQueueSend(s_queue, &c, 0) != pdTRUE) Serial.printf("[cmd] %d dropped, queue full\n", (int)cmd);
}

void net_on_linked() { linked_flag = true; }

// The net task notices the change in portal_loop().
void net_set_web_enabled(bool enabled) {
  if (enabled != g_settings.web_enabled) settings_save_web_enabled(enabled);
}

bool net_web_enabled() { return g_settings.web_enabled; }

void net_restart_soon() { restart_at = millis() + 1500; }

TaskHandle_t s_task = nullptr;

void net_start() {
  s_queue = xQueueCreate(16, sizeof(Command));
  xTaskCreatePinnedToCore(net_task, "net", 16384, nullptr, 2, &s_task, 0);
}

uint32_t net_stack_min_free() { return s_task ? uxTaskGetStackHighWaterMark(s_task) : 0; }
