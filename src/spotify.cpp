#include "spotify.h"

#include <algorithm>
#include <vector>

#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>

#include "config.h"
#include "https_client.h"
#include "settings.h"

namespace spotify {
namespace {

HttpsClient api("api.spotify.com");
HttpsClient accounts("accounts.spotify.com");
HttpsClient images("i.scdn.co");

String access_token;
uint32_t token_expires_at = 0;  // millis()
uint32_t rl_until = 0;
String last_err;

String random_verifier() {
  static const char* cs = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
  String v;
  for (int i = 0; i < 64; ++i) v += cs[esp_random() % 66];
  return v;
}

String base64url(const uint8_t* data, size_t len) {
  unsigned char out[64];
  size_t olen = 0;
  mbedtls_base64_encode(out, sizeof(out), &olen, data, len);
  String s;
  for (size_t i = 0; i < olen; ++i) {
    char c = out[i];
    if (c == '+') c = '-';
    else if (c == '/') c = '_';
    else if (c == '=') continue;
    s += c;
  }
  return s;
}

String challenge_for(const String& verifier) {
  uint8_t hash[32];
  mbedtls_sha256((const unsigned char*)verifier.c_str(), verifier.length(), hash, 0);
  return base64url(hash, sizeof(hash));
}

String query_param(const String& s, const char* name) {
  String key = String(name) + "=";
  int i = s.indexOf(key);
  while (i > 0 && s[i - 1] != '?' && s[i - 1] != '&') i = s.indexOf(key, i + 1);
  if (i < 0) return String();
  i += key.length();
  int end = s.indexOf('&', i);
  if (end < 0) end = s.indexOf('#', i);
  String v = end < 0 ? s.substring(i) : s.substring(i, end);
  v.trim();
  return v;
}

// Posts a form to accounts.spotify.com/api/token and stores the resulting tokens.
bool token_request(const String& form, String& error, bool* revoked) {
  int st = -1;
  for (int attempt = 0; attempt < 2 && st < 0; ++attempt) {
    if (attempt) delay(1500);  // one retry: a hiccup shouldn't fail a login
    st = accounts.request("POST", "/api/token", String(), "application/x-www-form-urlencoded",
                          (const uint8_t*)form.c_str(), form.length());
  }
  if (st < 0) {
    error = "Couldn't reach Spotify (" + accounts.last_error() + ")";
    accounts.stop();
    return false;
  }
  JsonDocument doc;
  DeserializationError de = deserializeJson(doc, accounts.body());
  accounts.body().drain();
  accounts.stop();  // token calls are rare; free the TLS session's RAM
  if (st != 200 || de) {
    String err = doc["error"] | "";
    error = doc["error_description"] | (err.length() ? err.c_str() : "Token request failed");
    if (revoked && (err == "invalid_grant" || err == "invalid_client")) *revoked = true;
    log_e("token request %d: %s", st, error.c_str());
    return false;
  }
  access_token = doc["access_token"] | "";
  uint32_t expires_in = doc["expires_in"] | 3600;
  token_expires_at = millis() + (expires_in - 60) * 1000UL;
  String refresh = doc["refresh_token"] | "";
  if (refresh.length()) settings_save_refresh_token(refresh);  // PKCE refresh tokens rotate
  return access_token.length() > 0;
}

void read_error(Result& r) {
  String body = api.body_string(1024);
  JsonDocument doc;
  if (!deserializeJson(doc, body)) {
    r.error = doc["error"]["message"] | "";
    r.reason = doc["error"]["reason"] | "";
    if (r.error.isEmpty()) r.error = r.reason;
  }
  log_w("API %d: %s", r.status, r.error.c_str());
}

void join_artists(JsonArrayConst artists, char* out, size_t n) {
  String s;
  int k = 0;
  for (JsonObjectConst a : artists) {
    if (k++ == 3) break;
    if (s.length()) s += ", ";
    s += a["name"] | "";
  }
  scopy(out, n, s.c_str());
}

void parse_device(JsonObjectConst d, DeviceInfo& out) {
  SCOPY(out.id, d["id"] | "");
  SCOPY(out.name, d["name"] | "");
  SCOPY(out.type, d["type"] | "");
  out.active = d["is_active"] | false;
  out.restricted = d["is_restricted"] | false;
  out.supports_volume = d["supports_volume"] | false;
  out.volume = d["volume_percent"].isNull() ? -1 : (int8_t)(d["volume_percent"] | 0);
}

void add_item(LibList& l, ItemKind kind, const char* title, const char* subtitle, const char* uri) {
  if (l.count >= LIB_MAX_ITEMS) return;
  LibItem& it = l.items[l.count++];
  it.kind = kind;
  SCOPY(it.title, title);
  SCOPY(it.subtitle, subtitle);
  SCOPY(it.uri, uri);
}

bool uris_array(const char* path, bool nested_track, String& out, int max, bool shuffle) {
  JsonDocument filter;
  if (nested_track) filter["items"][0]["track"]["uri"] = true;
  else filter["items"][0]["uri"] = true;
  JsonDocument doc;
  if (!call("GET", path, String(), &doc, &filter).ok()) return false;
  std::vector<String> uris;
  for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
    const char* u = nested_track ? (it["track"]["uri"] | "") : (it["uri"] | "");
    if (strncmp(u, "spotify:track:", 14) == 0) uris.push_back(u);
    if ((int)uris.size() >= max) break;
  }
  if (uris.empty()) return false;
  if (shuffle) {
    for (size_t i = uris.size() - 1; i > 0; --i) std::swap(uris[i], uris[esp_random() % (i + 1)]);
  }
  out = "[";
  for (size_t i = 0; i < uris.size(); ++i) {
    if (i) out += ',';
    out += '"';
    out += uris[i];
    out += '"';
  }
  out += "]";
  return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Authorization
// ---------------------------------------------------------------------------

String auth_url(const String& state) {
  // Reuse a recent verifier so a double tap (or a link prefetch) of the login
  // button doesn't invalidate the login that's already in progress.
  static uint32_t made_at = 0;
  String verifier = settings_pkce_verifier();
  if (verifier.isEmpty() || !made_at || millis() - made_at > 10 * 60 * 1000UL) {
    verifier = random_verifier();
    settings_save_pkce_verifier(verifier);
    made_at = millis();
  }
  String url = "https://accounts.spotify.com/authorize?response_type=code&client_id=";
  url += url_encode(g_settings.client_id);
  url += "&redirect_uri=" + url_encode(g_settings.redirect_uri);
  url += "&code_challenge_method=S256&code_challenge=" + challenge_for(verifier);
  url += "&scope=" + url_encode(SPOTIFY_SCOPES);
  if (state.length()) url += "&state=" + url_encode(state);
  return url;
}

bool exchange_code(const String& input, String& error) {
  String s = input;
  s.trim();
  String code = s;
  if (s.indexOf("error=") >= 0) {
    error = "Spotify said: " + query_param(s, "error");
    return false;
  }
  if (s.indexOf("code=") >= 0) code = query_param(s, "code");
  if (code.length() < 20) {
    error = "That doesn't look like a Spotify redirect URL / code.";
    return false;
  }
  String verifier = settings_pkce_verifier();
  if (verifier.isEmpty()) {
    error = "Start the login from this page first.";
    return false;
  }
  String form = "grant_type=authorization_code&code=" + url_encode(code) +
                "&redirect_uri=" + url_encode(g_settings.redirect_uri) +
                "&client_id=" + url_encode(g_settings.client_id) +
                "&code_verifier=" + url_encode(verifier);
  if (!token_request(form, error, nullptr)) return false;
  settings_save_pkce_verifier("");
  return true;
}

bool has_refresh_token() { return g_settings.refresh_token.length() > 0; }

void unlink() {
  access_token = "";
  token_expires_at = 0;
  settings_save_refresh_token("");
}

bool ensure_token(bool* revoked) {
  if (access_token.length() && (int32_t)(token_expires_at - millis()) > 0) return true;
  if (!has_refresh_token() || g_settings.client_id.isEmpty()) {
    if (revoked) *revoked = true;
    return false;
  }
  String form = "grant_type=refresh_token&refresh_token=" + url_encode(g_settings.refresh_token) +
                "&client_id=" + url_encode(g_settings.client_id);
  String err;
  return token_request(form, err, revoked);
}

uint32_t rate_limited_until() { return rl_until; }

void close_connections() {
  api.stop();
  images.stop();
  accounts.stop();
}

// ---------------------------------------------------------------------------
// Generic call
// ---------------------------------------------------------------------------

static Result call_impl(const char* method, const String& path, const String& json_body, JsonDocument* doc,
                        const JsonDocument* filter);

static void (*yield_hook)() = nullptr;
void set_yield_hook(void (*hook)()) { yield_hook = hook; }

Result call(const char* method, const String& path, const String& json_body, JsonDocument* doc,
            const JsonDocument* filter) {
  if (yield_hook) yield_hook();
  Result r = call_impl(method, path, json_body, doc, filter);
  if (!r.ok()) last_err = r.error;
  return r;
}

const String& last_error() { return last_err; }

static Result call_impl(const char* method, const String& path, const String& json_body, JsonDocument* doc,
                        const JsonDocument* filter) {
  Result r;
  if (rl_until && (int32_t)(rl_until - millis()) > 0) {
    r.status = 429;
    r.error = "Rate limited";
    return r;
  }
  rl_until = 0;
  for (int attempt = 0; attempt < 2; ++attempt) {
    bool revoked = false;
    if (!ensure_token(&revoked)) {
      r.status = revoked ? 401 : -1;
      r.error = revoked ? "Spotify authorization expired" : "Network error";
      return r;
    }
    String hdr = "Authorization: Bearer " + access_token + "\r\n";
    int st = api.request(method, "/v1" + path, hdr, json_body.length() ? "application/json" : nullptr,
                         (const uint8_t*)json_body.c_str(), json_body.length());
    r.status = st;
    if (st < 0) {
      r.error = "Network error";
      api.stop();
      return r;
    }
    if (st == 401 && attempt == 0) {
      api.body().drain();
      access_token = "";
      continue;
    }
    if (st == 429) {
      uint32_t wait = max<uint32_t>(api.retry_after_s(), 3);
      rl_until = millis() + wait * 1000UL;
      api.body().drain();
      r.error = "Rate limited";
      return r;
    }
    if (st >= 200 && st < 300) {
      if (doc && st != 204) {
        DeserializationError de = filter ? deserializeJson(*doc, api.body(), DeserializationOption::Filter(*filter))
                                         : deserializeJson(*doc, api.body());
        if (de && de != DeserializationError::EmptyInput) {
          // Partial data (out of memory, cut-off body) must not look like a valid answer.
          log_w("JSON %s: %s", path.c_str(), de.c_str());
          api.stop();
          r.status = -4;
          r.error = de == DeserializationError::NoMemory ? "Out of memory" : "Bad response from Spotify";
          return r;
        }
      }
      api.body().drain();
      if (api.body().failed()) {
        api.stop();
        if (doc) {
          r.status = -3;
          r.error = "Network error";
        }
      }
      return r;
    }
    read_error(r);
    return r;
  }
  return r;
}

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------

bool fetch_me(String& display_name, String& user_id) {
  JsonDocument filter;
  filter["display_name"] = true;
  filter["id"] = true;
  JsonDocument doc;
  if (!call("GET", "/me", String(), &doc, &filter).ok()) return false;
  user_id = doc["id"] | "";
  display_name = doc["display_name"] | user_id.c_str();
  return true;
}

int fetch_playback(PlaybackState& out) {
  JsonDocument filter;
  filter["is_playing"] = true;
  filter["shuffle_state"] = true;
  filter["repeat_state"] = true;
  filter["progress_ms"] = true;
  filter["currently_playing_type"] = true;
  JsonObject fd = filter["device"].to<JsonObject>();
  for (const char* k : {"id", "name", "type", "volume_percent", "supports_volume", "is_active", "is_restricted"})
    fd[k] = true;
  JsonObject fi = filter["item"].to<JsonObject>();
  for (const char* k : {"id", "uri", "name", "duration_ms", "type"}) fi[k] = true;
  fi["artists"][0]["name"] = true;
  fi["album"]["name"] = true;
  fi["album"]["images"][0]["url"] = true;
  fi["album"]["images"][0]["width"] = true;
  fi["show"]["name"] = true;
  fi["images"][0]["url"] = true;
  fi["images"][0]["width"] = true;

  JsonDocument doc;
  Result r = call("GET", "/me/player?market=from_token&additional_types=episode", String(), &doc, &filter);
  if (!r.ok()) return r.status;

  memset(&out, 0, sizeof(out));
  out.stamp_ms = millis();
  if (r.status == 204 || doc.isNull()) return 204;

  JsonObjectConst dev = doc["device"];
  out.has_device = !dev.isNull() && (dev["id"] | "")[0];
  if (out.has_device) parse_device(dev, out.device);
  out.playing = doc["is_playing"] | false;
  out.shuffle = doc["shuffle_state"] | false;
  const char* rep = doc["repeat_state"] | "off";
  out.repeat = !strcmp(rep, "track") ? RepeatMode::Track : !strcmp(rep, "context") ? RepeatMode::Context : RepeatMode::Off;
  out.progress_ms = doc["progress_ms"] | 0;

  JsonObjectConst item = doc["item"];
  if (item.isNull()) return 200;
  out.has_item = true;
  SCOPY(out.item_id, item["id"] | "");
  SCOPY(out.item_uri, item["uri"] | "");
  SCOPY(out.title, item["name"] | "");
  out.duration_ms = item["duration_ms"] | 0;
  out.is_episode = !strcmp(item["type"] | "", "episode");

  JsonArrayConst imgs;
  if (out.is_episode) {
    SCOPY(out.artist, item["show"]["name"] | "");
    imgs = item["images"];
  } else {
    join_artists(item["artists"], out.artist, sizeof(out.artist));
    SCOPY(out.album, item["album"]["name"] | "");
    imgs = item["album"]["images"];
  }
  // Pick the smallest image that is still at least ART_SIZE wide (usually the 300px one).
  const char* best = nullptr;
  int best_w = 0;
  for (JsonObjectConst im : imgs) {
    int w = im["width"] | 0;
    const char* u = im["url"] | "";
    if (!*u) continue;
    if (!best || (w >= ART_SIZE && (best_w < ART_SIZE || w < best_w)) || (best_w < ART_SIZE && w > best_w)) {
      best = u;
      best_w = w;
    }
  }
  SCOPY(out.art_url, best ? best : "");
  return 200;
}

int fetch_devices(DeviceInfo* out, uint8_t max, uint8_t& count) {
  JsonDocument doc;
  Result r = call("GET", "/me/player/devices", String(), &doc);
  count = 0;
  if (!r.ok()) return r.status;
  for (JsonObjectConst d : doc["devices"].as<JsonArrayConst>()) {
    if (count >= max) break;
    parse_device(d, out[count]);
    if (out[count].id[0]) count++;
  }
  return r.status;
}

bool check_liked(const char* uri, bool& liked) {
  JsonDocument doc;
  if (!call("GET", "/me/library/contains?uris=" + url_encode(uri), String(), &doc).ok()) return false;
  if (!doc.is<JsonArray>() || doc.as<JsonArray>().size() == 0) return false;
  liked = doc[0] | false;
  return true;
}

bool download_image(const char* url, uint8_t** data, size_t* len) {
  if (yield_hook) yield_hook();
  *data = nullptr;
  *len = 0;
  String u(url);
  if (!u.startsWith("https://")) return false;
  int slash = u.indexOf('/', 8);
  if (slash < 0) return false;
  String host = u.substring(8, slash);
  String path = u.substring(slash);

  HttpsClient* client = &images;
  HttpsClient* temp = nullptr;
  char* temp_host = nullptr;
  if (host != "i.scdn.co") {
    temp_host = strdup(host.c_str());  // must outlive the client
    temp = new HttpsClient(temp_host);
    client = temp;
  }
  int st = client->request("GET", path);
  bool ok = false;
  if (st == 200) {
    size_t cap = client->content_length() > 0 ? client->content_length() : 48 * 1024;
    const size_t limit = 160 * 1024;
    if (cap <= limit) {
      uint8_t* buf = (uint8_t*)malloc(cap);
      size_t got = 0;
      while (buf) {
        if (got == cap) {
          if (client->content_length() > 0 || cap >= limit) break;
          size_t ncap = min(cap * 2, limit);
          uint8_t* nb = (uint8_t*)realloc(buf, ncap);
          if (!nb) break;
          buf = nb;
          cap = ncap;
        }
        size_t n = client->body().readBytes((char*)buf + got, cap - got);
        if (!n) break;
        got += n;
      }
      bool complete = client->body().finished() && !client->body().failed() &&
                      (client->content_length() < 0 || got == (size_t)client->content_length());
      if (buf && got > 0 && complete) {
        *data = buf;
        *len = got;
        ok = true;
      } else {
        free(buf);
      }
    }
  }
  client->stop();  // drops any unread rest; art changes every few minutes, so no keep-alive
  if (temp) {
    temp->stop();
    delete temp;
    free(temp_host);
  }
  return ok;
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------

bool load_playlists(LibList& out) {
  JsonDocument filter;
  filter["items"][0]["name"] = true;
  filter["items"][0]["uri"] = true;
  filter["items"][0]["owner"]["display_name"] = true;
  JsonDocument doc;
  out.count = 0;
  if (!call("GET", "/me/playlists?limit=40", String(), &doc, &filter).ok()) return false;
  for (JsonObjectConst p : doc["items"].as<JsonArrayConst>()) {
    String sub = String("Playlist \xC2\xB7 ") + (p["owner"]["display_name"] | "");
    add_item(out, ItemKind::Playlist, p["name"] | "", sub.c_str(), p["uri"] | "");
  }
  return true;
}

bool load_albums(LibList& out) {
  JsonDocument filter;
  filter["items"][0]["album"]["name"] = true;
  filter["items"][0]["album"]["uri"] = true;
  filter["items"][0]["album"]["artists"][0]["name"] = true;
  JsonDocument doc;
  out.count = 0;
  if (!call("GET", "/me/albums?limit=40&market=from_token", String(), &doc, &filter).ok()) return false;
  for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
    JsonObjectConst a = it["album"];
    String sub = String("Album \xC2\xB7 ") + (a["artists"][0]["name"] | "");
    add_item(out, ItemKind::Album, a["name"] | "", sub.c_str(), a["uri"] | "");
  }
  return true;
}

bool load_for_you(LibList& out, const LibList* playlists) {
  out.count = 0;
  add_item(out, ItemKind::Liked, "Liked Songs", "Your library, shuffled", "liked");
  add_item(out, ItemKind::TopMix, "On Repeat Mix", "Your most played lately", "topmix");

  // --- Jump back in: distinct recent contexts (includes mixes & radios started elsewhere)
  {
    JsonDocument filter;
    filter["items"][0]["context"]["uri"] = true;
    filter["items"][0]["context"]["type"] = true;
    filter["items"][0]["track"]["album"]["name"] = true;
    filter["items"][0]["track"]["artists"][0]["name"] = true;
    JsonDocument doc;
    if (call("GET", "/me/player/recently-played?limit=50", String(), &doc, &filter).ok()) {
      uint8_t section_at = out.count;
      add_item(out, ItemKind::Section, "Jump back in", "", "");
      int added = 0;
      std::vector<String> seen;
      for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
        if (added >= 7) break;
        const char* uri = it["context"]["uri"] | "";
        const char* type = it["context"]["type"] | "";
        if (!*uri) continue;
        if (std::find(seen.begin(), seen.end(), String(uri)) != seen.end()) continue;
        seen.push_back(uri);
        const char* artist = it["track"]["artists"][0]["name"] | "";
        if (!strcmp(type, "album")) {
          String sub = String("Album \xC2\xB7 ") + artist;
          add_item(out, ItemKind::Album, it["track"]["album"]["name"] | "", sub.c_str(), uri);
        } else if (!strcmp(type, "artist")) {
          add_item(out, ItemKind::Artist, artist, "Artist", uri);
        } else if (!strcmp(type, "playlist")) {
          const LibItem* known = nullptr;
          if (playlists) {
            for (int i = 0; i < playlists->count; ++i)
              if (!strcmp(playlists->items[i].uri, uri)) known = &playlists->items[i];
          }
          if (known) {
            add_item(out, ItemKind::Playlist, known->title, known->subtitle, uri);
          } else {
            // Spotify-made playlists (Daily Mix, radio, Discover Weekly) can't be read by
            // development-mode apps, but they can still be played.
            JsonDocument pf;
            pf["name"] = true;
            JsonDocument pd;
            String id = String(uri).substring(17);
            if (call("GET", "/playlists/" + id + "?fields=name", String(), &pd, &pf).ok() && (pd["name"] | "")[0]) {
              add_item(out, ItemKind::Playlist, pd["name"] | "", "Playlist", uri);
            } else {
              String title = String(artist) + " Mix";
              add_item(out, ItemKind::Playlist, title.c_str(), "Made for you by Spotify", uri);
            }
          }
        } else {
          continue;  // collection (Liked Songs is already listed), shows, etc.
        }
        added++;
      }
      if (!added) out.count = section_at;
    }
  }

  // --- Top artists: playing an artist context gives an endless mix of their music
  {
    JsonDocument filter;
    filter["items"][0]["name"] = true;
    filter["items"][0]["uri"] = true;
    JsonDocument doc;
    bool ok = call("GET", "/me/top/artists?limit=6&time_range=short_term", String(), &doc, &filter).ok();
    if (ok && doc["items"].as<JsonArrayConst>().size() == 0) {
      doc.clear();
      ok = call("GET", "/me/top/artists?limit=6&time_range=medium_term", String(), &doc, &filter).ok();
    }
    if (ok && doc["items"].as<JsonArrayConst>().size()) {
      add_item(out, ItemKind::Section, "Your top artists", "", "");
      for (JsonObjectConst a : doc["items"].as<JsonArrayConst>())
        add_item(out, ItemKind::Artist, a["name"] | "", "Artist mix", a["uri"] | "");
    }
  }
  return true;
}

bool top_track_uris(String& out, int max) {
  if (uris_array("/me/top/tracks?limit=50&time_range=short_term", false, out, max, true)) return true;
  return uris_array("/me/top/tracks?limit=50&time_range=medium_term", false, out, max, true);
}

bool liked_track_uris(String& out, int max) {
  return uris_array("/me/tracks?limit=50", true, out, max, true);
}

}  // namespace spotify
