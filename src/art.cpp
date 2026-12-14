#include "art.h"

#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "config.h"

namespace {

// Reads width/height from the JPEG SOF marker.
bool jpeg_size(const uint8_t* d, size_t n, int& w, int& h) {
  size_t i = 2;
  while (i + 9 < n) {
    if (d[i] != 0xFF) {
      ++i;
      continue;
    }
    uint8_t m = d[i + 1];
    if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
      i += 2;
      continue;
    }
    size_t seg = (d[i + 2] << 8) | d[i + 3];
    if ((m >= 0xC0 && m <= 0xC3) || (m >= 0xC5 && m <= 0xC7) || (m >= 0xC9 && m <= 0xCB) ||
        (m >= 0xCD && m <= 0xCF)) {
      h = (d[i + 5] << 8) | d[i + 6];
      w = (d[i + 7] << 8) | d[i + 8];
      return w > 0 && h > 0;
    }
    i += 2 + seg;
  }
  return false;
}

void rgb_to_hsv(float r, float g, float b, float& h, float& s, float& v) {
  float mx = max(r, max(g, b)), mn = min(r, min(g, b));
  v = mx;
  float d = mx - mn;
  s = mx > 0 ? d / mx : 0;
  if (d <= 0) {
    h = 0;
    return;
  }
  if (mx == r) h = fmodf((g - b) / d, 6.f);
  else if (mx == g) h = (b - r) / d + 2.f;
  else h = (r - g) / d + 4.f;
  h *= 60.f;
  if (h < 0) h += 360.f;
}

uint32_t hsv_to_rgb(float h, float s, float v) {
  float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.f, 2.f) - 1)), m = v - c;
  float r, g, b;
  if (h < 60) r = c, g = x, b = 0;
  else if (h < 120) r = x, g = c, b = 0;
  else if (h < 180) r = 0, g = c, b = x;
  else if (h < 240) r = 0, g = x, b = c;
  else if (h < 300) r = x, g = 0, b = c;
  else r = c, g = 0, b = x;
  auto to8 = [](float f) { return (uint32_t)constrain((int)lroundf(f * 255.f), 0, 255); };
  return (to8(r + m) << 16) | (to8(g + m) << 8) | to8(b + m);
}

// Picks a representative colour: a saturation-weighted hue histogram, so a
// small vivid area wins over large grey ones, then normalises brightness.
uint32_t dominant_color(const uint16_t* px, int count) {
  constexpr int BINS = 24;
  float weight[BINS] = {0}, sr[BINS] = {0}, sg[BINS] = {0}, sb[BINS] = {0};
  float total_r = 0, total_g = 0, total_b = 0;
  int samples = 0;
  for (int i = 0; i < count; i += 7) {
    uint16_t c = px[i];
    float r = ((c >> 11) & 31) / 31.f, g = ((c >> 5) & 63) / 63.f, b = (c & 31) / 31.f;
    total_r += r, total_g += g, total_b += b;
    samples++;
    float h, s, v;
    rgb_to_hsv(r, g, b, h, s, v);
    if (v < 0.12f || s < 0.18f) continue;
    float w = s * s * (0.3f + v);
    int bin = (int)(h / (360.f / BINS)) % BINS;
    weight[bin] += w;
    sr[bin] += r * w, sg[bin] += g * w, sb[bin] += b * w;
  }
  int best = -1;
  float best_w = 0;
  for (int i = 0; i < BINS; ++i) {
    // include neighbours so a hue split across two bins still wins
    float w = weight[i] + 0.5f * (weight[(i + 1) % BINS] + weight[(i + BINS - 1) % BINS]);
    if (w > best_w) best_w = w, best = i;
  }
  float r, g, b;
  if (best >= 0 && weight[best] > samples * 0.01f) {
    r = sr[best] / weight[best], g = sg[best] / weight[best], b = sb[best] / weight[best];
  } else {
    r = total_r / max(samples, 1), g = total_g / max(samples, 1), b = total_b / max(samples, 1);
  }
  float h, s, v;
  rgb_to_hsv(r, g, b, h, s, v);
  // Background tint: keep the hue, moderate saturation, fixed darkish value.
  s = min(s, 0.75f);
  v = 0.42f;
  return hsv_to_rgb(h, s, v);
}

}  // namespace

uint16_t* art_decode(const uint8_t* jpg, size_t len, uint32_t* dominant_rgb) {
  int w = 0, h = 0;
  if (!jpeg_size(jpg, len, w, h)) return nullptr;
  const int n = ART_SIZE * ART_SIZE;
  uint16_t* px = (uint16_t*)heap_caps_malloc(n * 2, MALLOC_CAP_8BIT);
  if (!px) return nullptr;

  // Render with LovyanGFX's JPEG decoder into our buffer via a sprite wrapper.
  lgfx::LGFX_Sprite spr;
  spr.setColorDepth(16);
  spr.setBuffer(px, ART_SIZE, ART_SIZE, 16);
  spr.fillScreen(0);
  // Scale to cover the square (center-crop non-square images).
  float scale = (float)ART_SIZE / (float)min(w, h);
  int off_x = (int)((w * scale - ART_SIZE) / 2);
  int off_y = (int)((h * scale - ART_SIZE) / 2);
  bool ok = spr.drawJpg(jpg, len, 0, 0, ART_SIZE, ART_SIZE, off_x, off_y, scale, scale);
  if (!ok) {
    free(px);
    return nullptr;
  }
  // The sprite stores big-endian RGB565; LVGL wants native little-endian.
  for (int i = 0; i < n; ++i) px[i] = (px[i] >> 8) | (px[i] << 8);
  if (dominant_rgb) *dominant_rgb = dominant_color(px, n);
  return px;
}
