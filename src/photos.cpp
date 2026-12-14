#include "photos.h"

#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <algorithm>

#include "config.h"

namespace {
fs::FS* g_fs = nullptr;
bool g_sd = false;
volatile uint32_t g_version = 1;
SPIClass sd_spi(VSPI);
SemaphoreHandle_t g_lock = nullptr;  // created in photos_begin, before the net task starts
}  // namespace

PhotoLock::PhotoLock() {
  if (g_lock) xSemaphoreTake(g_lock, portMAX_DELAY);
}
PhotoLock::~PhotoLock() {
  if (g_lock) xSemaphoreGive(g_lock);
}

bool photos_begin() {
  if (!g_lock) g_lock = xSemaphoreCreateMutex();
  sd_spi.begin(PIN_SD_SCLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  if (SD.begin(PIN_SD_CS, sd_spi, 20000000, "/sd", 4) && SD.cardType() != CARD_NONE) {
    g_fs = &SD;
    g_sd = true;
  } else {
    SD.end();
    sd_spi.end();
    if (LittleFS.begin(true, "/littlefs", 4, "spiffs")) g_fs = &LittleFS;
  }
  if (!g_fs) {
    log_e("no photo storage available");
    return false;
  }
  if (!g_fs->exists(PHOTO_DIR)) g_fs->mkdir(PHOTO_DIR);
  // Drop empty leftovers of uploads interrupted by a reboot.
  {
    std::vector<String> empty;
    File dir = g_fs->open(PHOTO_DIR);
    for (File f = dir ? dir.openNextFile() : File(); f; f = dir.openNextFile()) {
      String n = f.name();  // base name on Arduino-ESP32 3.x; strip a path just in case
      n = n.substring(n.lastIndexOf('/') + 1);
      if (!f.isDirectory() && f.size() == 0) empty.push_back(photos_path(n));
      f.close();
    }
    for (auto& p : empty) g_fs->remove(p);
  }
  log_i("photos on %s: %u files", photos_storage_name(), (unsigned)photos_list().size());
  return true;
}

fs::FS* photos_fs() { return g_fs; }

const char* photos_storage_name() { return g_sd ? "SD card" : "internal flash"; }

uint64_t photos_free_bytes() {
  if (!g_fs) return 0;
  if (g_sd) return SD.totalBytes() - SD.usedBytes();
  return LittleFS.totalBytes() - LittleFS.usedBytes();
}

uint64_t photos_total_bytes() {
  if (!g_fs) return 0;
  return g_sd ? SD.totalBytes() : LittleFS.totalBytes();
}

bool photos_valid_name(const String& n) {
  if (n.isEmpty() || n.length() > 40 || !n.endsWith(".jpg")) return false;
  for (char c : n)
    if (!isalnum((unsigned char)c) && c != '_' && c != '-' && c != '.') return false;
  return n[0] != '.';
}

String photos_path(const String& name) { return String(PHOTO_DIR "/") + name; }

String photos_new_name() {
  char buf[32];
  snprintf(buf, sizeof buf, "p%08lx%04x.jpg", (unsigned long)(time(nullptr) ^ millis()), (unsigned)(esp_random() & 0xFFFF));
  return buf;
}

std::vector<String> photos_list() {
  std::vector<String> out;
  if (!g_fs) return out;
  File dir = g_fs->open(PHOTO_DIR);
  if (!dir || !dir.isDirectory()) return out;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String n = f.name();
    int slash = n.lastIndexOf('/');
    if (slash >= 0) n = n.substring(slash + 1);
    if (!f.isDirectory() && photos_valid_name(n) && f.size() > 0) out.push_back(n);
    f.close();
  }
  std::sort(out.begin(), out.end());
  return out;
}

bool photos_remove(const String& name) {
  if (!g_fs || !photos_valid_name(name)) return false;
  bool ok;
  {
    PhotoLock lock;  // waits for a photo being drawn right now
    ok = g_fs->remove(photos_path(name));
  }
  if (ok) photos_changed();
  return ok;
}

uint32_t photos_version() { return g_version; }
void photos_changed() { g_version = g_version + 1; }

const char* photos_check_jpeg(const String& name) {
  if (!g_fs) return "No storage";
  File f = g_fs->open(photos_path(name), "r");
  if (!f) return "Can't read the upload";
  uint8_t h[4096];
  size_t n = f.read(h, sizeof h);
  f.close();
  if (n < 4 || h[0] != 0xFF || h[1] != 0xD8) return "Not a JPEG image";
  size_t i = 2;
  while (i + 9 < n) {
    if (h[i] != 0xFF) return "Corrupt JPEG";
    uint8_t m = h[i + 1];
    if (m == 0xFF) { ++i; continue; }
    size_t seg = (h[i + 2] << 8) | h[i + 3];
    if (m == 0xC0 || m == 0xC1) {
      int hh = (h[i + 5] << 8) | h[i + 6], ww = (h[i + 7] << 8) | h[i + 8];
      if (ww != SCREEN_W || hh != SCREEN_H) return "Photo must be 320x240 (use the web page to add photos)";
      return nullptr;
    }
    if (m >= 0xC2 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) return "Progressive/unsupported JPEG";
    i += 2 + seg;
  }
  return "JPEG header not found";
}
