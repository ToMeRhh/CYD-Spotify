#pragma once
// State shared between the network task (producer) and the UI (consumer).
// Every block has a version counter; the UI re-renders a block when its
// version changes. Access is guarded by a single mutex (model_lock()).
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

enum class RepeatMode : uint8_t { Off, Context, Track };

struct DeviceInfo {
  char id[48];
  char name[48];
  char type[20];
  bool active;
  bool restricted;
  bool supports_volume;
  int8_t volume;  // -1 = unknown
};

struct PlaybackState {
  bool has_device;
  bool has_item;
  bool playing;
  bool shuffle;
  RepeatMode repeat;
  bool is_episode;
  char item_id[32];
  char item_uri[64];
  char title[128];
  char artist[128];
  char album[96];
  char art_url[128];
  uint32_t progress_ms;
  uint32_t duration_ms;
  uint32_t stamp_ms;  // millis() when progress_ms was valid
  bool liked;
  bool liked_known;
  DeviceInfo device;
};

enum class ItemKind : uint8_t { Section, Liked, TopMix, Playlist, Album, Artist };

struct LibItem {
  ItemKind kind;
  char title[64];
  char subtitle[48];
  char uri[48];  // spotify:<type>:<22-char id> is at most 39 characters
};

enum class LibTab : uint8_t { ForYou = 0, Playlists = 1, Albums = 2 };
constexpr int LIB_TAB_COUNT = 3;
constexpr int LIB_MAX_ITEMS = 32;  // RAM is tight: 4 copies of each list exist

struct LibList {
  LibItem items[LIB_MAX_ITEMS];
  uint8_t count;
  bool loading;
  bool error;
  uint32_t loaded_at;
};

constexpr int MAX_DEVICES = 10;

enum class AppPhase : uint8_t {
  Boot,          // starting up
  WifiSetup,     // soft-AP portal is running, waiting for Wi-Fi credentials
  Connecting,    // joining Wi-Fi
  NeedLink,      // on Wi-Fi, needs Spotify app id / authorization
  Ready,         // linked; normal operation
};

struct AppModel {
  // status
  AppPhase phase;
  char ip[16];
  char ssid[33];
  char status_msg[96];
  char user_name[64];
  uint32_t v_status;

  // playback
  PlaybackState pb;
  uint32_t v_playback;

  // album art: produced by the net task, taken over by the UI
  uint16_t* art_pending;      // RGB565 ART_SIZE x ART_SIZE, ownership passes to the UI
  uint32_t art_color_pending; // dominant colour 0xRRGGBB
  bool art_clear_pending;     // no art for the current item
  bool art_on_screen;         // the UI holds an art buffer (set by the UI)
  uint32_t v_art;

  // library
  LibList lib[LIB_TAB_COUNT];
  uint32_t v_lib[LIB_TAB_COUNT];

  // devices
  DeviceInfo devices[MAX_DEVICES];
  uint8_t device_count;
  bool devices_loading;
  uint32_t v_devices;

  // toast
  char toast[96];
  uint32_t v_toast;
};

extern AppModel g_model;

void model_init();
void model_lock();
void model_unlock();

struct ModelGuard {
  ModelGuard() { model_lock(); }
  ~ModelGuard() { model_unlock(); }
};

// Posts a short message to the on-screen toast.
void model_toast(const char* fmt, ...);
void model_set_status(AppPhase phase, const char* msg = nullptr);

// Safe bounded copy.
inline void scopy(char* dst, size_t n, const char* src) {
  if (!n) return;
  if (!src) src = "";
  size_t len = strlen(src);
  if (len >= n) {
    // Truncate on a UTF-8 character boundary.
    len = n - 1;
    while (len > 0 && ((uint8_t)src[len] & 0xC0) == 0x80) --len;
  }
  memcpy(dst, src, len);
  dst[len] = 0;
}
#define SCOPY(dst, src) scopy((dst), sizeof(dst), (src))

// ---------------------------------------------------------------------------
// Commands: UI -> network task
// ---------------------------------------------------------------------------
enum class Cmd : uint8_t {
  PlayPause,
  Next,
  Previous,
  Seek,          // arg = position ms
  Volume,        // arg = 0..100
  ToggleShuffle,
  CycleRepeat,
  ToggleLike,
  PlayItem,      // arg = ItemKind, str = uri
  LoadLibrary,   // arg = LibTab, arg2 = force
  LoadDevices,
  Transfer,      // str = device id
  Refresh,       // poll now
};

struct Command {
  Cmd cmd;
  int32_t arg;
  int32_t arg2;
  char str[72];
  uint32_t sent_ms;  // when the UI queued it (for the latency log)
};

void net_send(Cmd cmd, int32_t arg = 0, const char* str = nullptr, int32_t arg2 = 0);
