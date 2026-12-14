#pragma once
// Spotify Web API client. Used only from the network task.
#include <Arduino.h>
#include <ArduinoJson.h>

#include "model.h"

namespace spotify {

// --- Authorization (Authorization Code with PKCE; no client secret on the device) ---

// Builds the authorize URL and stores a fresh PKCE verifier. `state` is passed through.
String auth_url(const String& state);
// Exchanges an authorization code (or a pasted redirect URL containing one).
bool exchange_code(const String& code_or_url, String& error);
bool has_refresh_token();
void unlink();
// Ensures a valid access token. Returns false if the refresh token is no longer valid.
bool ensure_token(bool* revoked = nullptr);

// --- Calls ---

struct Result {
  int status = 0;        // HTTP status, or <0 for transport errors
  String error;          // Spotify error message, if any
  String reason;         // Spotify error reason code (player errors), e.g. NO_ACTIVE_DEVICE
  bool ok() const { return status >= 200 && status < 300; }
};

// Generic request. If `doc` is given the JSON body is parsed into it (with an optional filter).
Result call(const char* method, const String& path, const String& json_body = String(),
            JsonDocument* doc = nullptr, const JsonDocument* filter = nullptr);

// Message of the most recent failed call.
const String& last_error();

bool fetch_me(String& display_name, String& user_id);
// Returns HTTP status: 200 = playing info, 204 = nothing active.
int fetch_playback(PlaybackState& out);
int fetch_devices(DeviceInfo* out, uint8_t max, uint8_t& count);
bool check_liked(const char* track_uri, bool& liked);

// Image download into a malloc()ed buffer that the caller frees.
bool download_image(const char* url, uint8_t** data, size_t* len);

// Library builders.
bool load_playlists(LibList& out);
bool load_albums(LibList& out);
bool load_for_you(LibList& out, const LibList* playlists);

// Builds a JSON array of up to `max` track URIs from the user's top tracks / liked songs.
bool top_track_uris(String& json_array, int max);
bool liked_track_uris(String& json_array, int max);

uint32_t rate_limited_until();
// Closes kept-alive TLS sessions (frees ~35 KB each), e.g. before decoding album art.
void close_connections();

// Called before each request (and image download). The network task uses it to
// handle button presses in the middle of multi-request background work.
void set_yield_hook(void (*hook)());

}  // namespace spotify
