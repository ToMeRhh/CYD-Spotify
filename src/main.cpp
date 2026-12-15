// CYD-Spotify — a Spotify controller for the ESP32-2432S028 "Cheap Yellow Display".
//
// Core 1 (Arduino loop): LVGL rendering + touch.
// Core 0 (net task):     Wi-Fi, setup web portal, Spotify Web API.
#include <Arduino.h>
#include <lvgl.h>

#include "art.h"
#include "config.h"
#include "display.h"
#include "mem_report.h"
#include "model.h"
#include "net.h"
#include "photos.h"
#include "screensaver.h"
#include "settings.h"
#include "ui/ui.h"

// Holding BOOT while powering on: ~1 s = recalibrate touch, 6 s = factory reset.
static void check_boot_button() {
  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
  delay(20);
  if (digitalRead(PIN_BOOT_BTN) != LOW) return;
  uint32_t start = millis();
  while (digitalRead(PIN_BOOT_BTN) == LOW && millis() - start < 6000) delay(20);
  uint32_t held = millis() - start;
  if (held >= 6000) {
    Serial.println("BOOT held 6s: factory reset");
    settings_factory_reset();
    settings_clear_touch_cal();
  } else if (held >= 500) {
    Serial.println("BOOT held: touch recalibration");
    settings_clear_touch_cal();
  }
}

void setup() {
  Serial.begin(115200);
  settings_load();
  check_boot_button();
  model_init();
  mem_mark("boot");
  art_buffer();  // reserve the 45 KB album-art buffer while RAM is still in one piece
  photos_begin();  // SD card on SPI3 (touch is bit-banged, so they don't collide)
  display_init();
  mem_mark("display");
  ui_init();
  mem_mark("ui");
  net_start();
}

void loop() {
  uint32_t wait = 10;
  uint32_t t0 = millis();
  // While the screensaver owns the panel, LVGL must not render over it.
  if (!saver_active()) wait = lv_timer_handler();
  ui_update();
  saver_loop();
  uint32_t ms = millis() - t0;
  if (ms > 300) Serial.printf("[ui] screen busy for %u ms\n", (unsigned)ms);  // taps wait meanwhile
  delay(min<uint32_t>(wait, 10));
}
