// Native LVGL host: a 320x240 RGB565 display that renders into memory, a
// scripted pointer, a fake clock, and a tiny PNG writer (no libraries).
#include "sim.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "config.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"

namespace {

uint32_t g_tick = 0;
uint16_t g_fb[SCREEN_W * SCREEN_H];
uint16_t g_draw[SCREEN_W * SCREEN_H];
int g_fails = 0;
int g_tx = 0, g_ty = 0;
bool g_pressed = false;

uint32_t tick_cb() { return g_tick; }

void flush_cb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* src = (const uint16_t*)px;
  int w = lv_area_get_width(a);
  for (int y = a->y1; y <= a->y2; ++y) memcpy(&g_fb[y * SCREEN_W + a->x1], &src[(y - a->y1) * w], w * 2);
  lv_display_flush_ready(d);
}

void read_cb(lv_indev_t*, lv_indev_data_t* data) {
  data->point.x = g_tx;
  data->point.y = g_ty;
  data->state = g_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// --- PNG (stored deflate blocks) -------------------------------------------
uint32_t crc_table[256];
void crc_init() {
  for (uint32_t n = 0; n < 256; ++n) {
    uint32_t c = n;
    for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    crc_table[n] = c;
  }
}
uint32_t crc(uint32_t c, const uint8_t* b, size_t n) {
  for (size_t i = 0; i < n; ++i) c = crc_table[(c ^ b[i]) & 0xFF] ^ (c >> 8);
  return c;
}
void put32(FILE* f, uint32_t v) {
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  fwrite(b, 1, 4, f);
}
void chunk(FILE* f, const char* type, const uint8_t* data, size_t n) {
  put32(f, (uint32_t)n);
  fwrite(type, 1, 4, f);
  if (n) fwrite(data, 1, n, f);
  uint32_t c = crc(0xFFFFFFFFu, (const uint8_t*)type, 4);
  put32(f, crc(c, data, n) ^ 0xFFFFFFFFu);
}
bool write_png(const char* path) {
  const int W = SCREEN_W, H = SCREEN_H, row = 1 + W * 3;
  static uint8_t raw[SCREEN_H * (1 + SCREEN_W * 3)];
  for (int y = 0; y < H; ++y) {
    uint8_t* r = &raw[y * row];
    r[0] = 0;
    for (int x = 0; x < W; ++x) {
      uint16_t p = g_fb[y * W + x];
      uint8_t R = (p >> 11) & 0x1F, G = (p >> 5) & 0x3F, B = p & 0x1F;
      r[1 + x * 3] = (R << 3) | (R >> 2);
      r[2 + x * 3] = (G << 2) | (G >> 4);
      r[3 + x * 3] = (B << 3) | (B >> 2);
    }
  }
  const size_t n = sizeof raw;
  static uint8_t z[sizeof raw + (sizeof raw / 65535 + 1) * 5 + 6];
  size_t o = 0;
  z[o++] = 0x78, z[o++] = 0x01;
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; ++i) a = (a + raw[i]) % 65521, b = (b + a) % 65521;
  for (size_t i = 0; i < n;) {
    size_t len = n - i > 65535 ? 65535 : n - i;
    z[o++] = i + len == n ? 1 : 0;
    z[o++] = len & 0xFF, z[o++] = len >> 8, z[o++] = ~len & 0xFF, z[o++] = (~len >> 8) & 0xFF;
    memcpy(&z[o], &raw[i], len);
    o += len, i += len;
  }
  z[o++] = b >> 8, z[o++] = b & 0xFF, z[o++] = a >> 8, z[o++] = a & 0xFF;
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  static const uint8_t sig[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
  fwrite(sig, 1, 8, f);
  uint8_t ihdr[13] = {0, 0, W >> 8, W & 0xFF, 0, 0, H >> 8, H & 0xFF, 8, 2, 0, 0, 0};
  chunk(f, "IHDR", ihdr, 13);
  chunk(f, "IDAT", z, o);
  chunk(f, "IEND", nullptr, 0);
  fclose(f);
  return true;
}

}  // namespace

void sim_init() {
  crc_init();
  lv_init();
  lv_tick_set_cb(tick_cb);
  lv_display_t* d = lv_display_create(SCREEN_W, SCREEN_H);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(d, g_draw, nullptr, sizeof g_draw, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(d, flush_cb);
  lv_indev_t* in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, read_cb);
  model_init();
  ui_init();
  ui_go(Screen::Now);
  sim_advance(400);
}

void sim_advance(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 5) {
    g_tick += 5;
    lv_timer_handler();
  }
}

void sim_render(const char* name) {
  sim_advance(20);
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(nullptr);
  mkdir("tools/sim/out", 0755);
  char path[256];
  snprintf(path, sizeof path, "tools/sim/out/%s.png", name);
  if (!write_png(path)) sim_fail(name, "could not write the PNG");
}

lv_obj_t* sim_hit(int x, int y) {
  lv_point_t p = {x, y};
  lv_obj_t* o = lv_indev_search_obj(lv_layer_top(), &p);
  return o ? o : lv_indev_search_obj(lv_screen_active(), &p);
}

void sim_click(lv_obj_t* obj) {
  lv_obj_send_event(obj, LV_EVENT_PRESSED, nullptr);
  lv_obj_send_event(obj, LV_EVENT_RELEASED, nullptr);
  lv_obj_send_event(obj, LV_EVENT_CLICKED, nullptr);
}

void sim_tap(int x, int y) {
  g_tx = x, g_ty = y, g_pressed = true;
  sim_advance(60);
  g_pressed = false;
  sim_advance(60);
}

void sim_drag(int x0, int y0, int x1, int y1) {
  g_tx = x0, g_ty = y0, g_pressed = true;
  sim_advance(60);
  for (int i = 1; i <= 10; ++i) {
    g_tx = x0 + (x1 - x0) * i / 10, g_ty = y0 + (y1 - y0) * i / 10;
    sim_advance(30);
  }
  g_pressed = false;
  sim_advance(60);
}

void sim_fail(const char* scenario, const char* why) {
  printf("FAIL %s: %s\n", scenario, why);
  ++g_fails;
}
int sim_failures() { return g_fails; }

PlaybackState sim_pb(const char* title, const char* artist, bool playing) {
  PlaybackState pb;
  memset(&pb, 0, sizeof pb);
  pb.has_device = true;
  pb.has_item = true;
  pb.playing = playing;
  SCOPY(pb.title, title);
  SCOPY(pb.artist, artist);
  pb.duration_ms = 225000;
  pb.progress_ms = 83000;
  pb.stamp_ms = lv_tick_get();
  pb.liked_known = true;
  SCOPY(pb.device.name, "Living room");
  SCOPY(pb.device.type, "Speaker");
  pb.device.active = true;
  return pb;
}
