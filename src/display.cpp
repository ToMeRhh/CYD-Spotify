#include "display.h"

#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lvgl.h>

#include "config.h"
#include "settings.h"

namespace {

// XPT2046 read over bit-banged SPI. The CYD wires touch to pins that would need
// the SPI3 peripheral, which the SD card slot needs too; doing touch in software
// leaves SPI3 free for the SD card. Same protocol and filtering as
// lgfx::Touch_XPT2046, so LovyanGFX's calibration keeps working.
class TouchXPT2046Soft : public lgfx::ITouch {
 public:
  TouchXPT2046Soft() {
    _cfg.x_min = TOUCH_X_MIN;
    _cfg.x_max = TOUCH_X_MAX;
    _cfg.y_min = TOUCH_Y_MIN;
    _cfg.y_max = TOUCH_Y_MAX;
  }

  bool init() override {
    pinMode(PIN_TOUCH_CS, OUTPUT);
    digitalWrite(PIN_TOUCH_CS, HIGH);
    pinMode(PIN_TOUCH_SCLK, OUTPUT);
    digitalWrite(PIN_TOUCH_SCLK, LOW);
    pinMode(PIN_TOUCH_MOSI, OUTPUT);
    pinMode(PIN_TOUCH_MISO, INPUT);
    pinMode(PIN_TOUCH_IRQ, INPUT);
    return true;
  }
  void wakeup() override {}
  void sleep() override {}

  uint_fast8_t getTouchRaw(lgfx::touch_point_t* tp, uint_fast8_t count) override {
    if (!count) return 0;
    tp->size = 0;
    if (digitalRead(PIN_TOUCH_IRQ)) return 0;  // IRQ is low while pressed

    uint8_t data[57];
    memset(data, 0, 8);
    data[0] = 0x91;
    data[2] = 0xB1;
    data[4] = 0xD1;
    data[6] = 0xC1;
    data[56] = 0x80;  // power down afterwards
    memcpy(&data[8], data, 8);
    memcpy(&data[16], data, 16);
    memcpy(&data[32], data, 24);

    digitalWrite(PIN_TOUCH_CS, LOW);
    for (int i = 0; i < 57; ++i) data[i] = transfer(data[i]);
    digitalWrite(PIN_TOUCH_CS, HIGH);

    size_t ix = 0, iy = 0, iz = 0;
    uint_fast16_t xt[7], yt[7], zt[7];
    for (size_t j = 0; j < 7; ++j) {
      const uint8_t* d = &data[j * 8];
      int x = (d[5] << 8 | d[6]) >> 3;
      int y = (d[1] << 8 | d[2]) >> 3;
      int z = 0x3200 + y - x + (((d[3] << 8 | d[4]) - (d[7] << 8 | d[8])) >> 1);
      if (x > 128 && x <= 3968) xt[ix++] = x;
      if (y > 128 && y <= 3968) yt[iy++] = y;
      if (z > 0) zt[iz++] = z;
    }
    if (ix < 3 || iy < 3 || iz < 3) return 0;
    std::sort(xt, xt + ix);
    std::sort(yt, yt + iy);
    std::sort(zt, zt + iz);
    tp->x = xt[ix >> 1];
    tp->y = yt[iy >> 1];
    tp->size = zt[iz >> 1] >> 8;
    return tp->size ? 1 : 0;
  }

 private:
  // SPI mode 0, MSB first, ~1 MHz (XPT2046 max is 2.5 MHz).
  static uint8_t transfer(uint8_t out) {
    uint8_t in = 0;
    for (int b = 7; b >= 0; --b) {
      digitalWrite(PIN_TOUCH_MOSI, (out >> b) & 1);
      delayMicroseconds(1);
      digitalWrite(PIN_TOUCH_SCLK, HIGH);
      in = (in << 1) | digitalRead(PIN_TOUCH_MISO);
      delayMicroseconds(1);
      digitalWrite(PIN_TOUCH_SCLK, LOW);
    }
    return in;
  }
};

class LGFX : public lgfx::LGFX_Device {
#if defined(CYD_PANEL_ST7789)
  lgfx::Panel_ST7789 panel_;
#else
  lgfx::Panel_ILI9341 panel_;
#endif
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
  TouchXPT2046Soft touch_;

 public:
  LGFX() {
    {
      auto cfg = bus_.config();
      cfg.spi_host = SPI2_HOST;  // HSPI
      cfg.spi_mode = 0;
      cfg.freq_write = 55000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_TFT_SCLK;
      cfg.pin_mosi = PIN_TFT_MOSI;
      cfg.pin_miso = PIN_TFT_MISO;
      cfg.pin_dc = PIN_TFT_DC;
      bus_.config(cfg);
      panel_.setBus(&bus_);
    }
    {
      auto cfg = panel_.config();
      cfg.pin_cs = PIN_TFT_CS;
      cfg.pin_rst = -1;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
#if defined(CYD_PANEL_ST7789)
      cfg.invert = true;
#else
      cfg.invert = false;
#endif
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      panel_.config(cfg);
    }
    {
      auto cfg = light_.config();
      cfg.pin_bl = PIN_TFT_BL;
      cfg.invert = false;
      cfg.freq = 12000;
      cfg.pwm_channel = 7;
      light_.config(cfg);
      panel_.setLight(&light_);
    }
    {
      auto cfg = touch_.config();
      cfg.x_min = TOUCH_X_MIN;
      cfg.x_max = TOUCH_X_MAX;
      cfg.y_min = TOUCH_Y_MIN;
      cfg.y_max = TOUCH_Y_MAX;
      cfg.pin_int = PIN_TOUCH_IRQ;
      cfg.offset_rotation = 0;
      cfg.spi_host = -1;  // unused: bit-banged
      touch_.config(cfg);
      panel_.setTouch(&touch_);
    }
    setPanel(&panel_);
  }
};

LGFX tft;
lv_display_t* disp = nullptr;
uint32_t last_activity = 0;
bool dimmed = false;
bool wake_swallow = false;  // first touch after dim only wakes the screen

constexpr int BUF_LINES = 15;  // 9.6 KB; every KB counts for TLS on this chip

void flush_cb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint32_t w = lv_area_get_width(a);
  const uint32_t h = lv_area_get_height(a);
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.writePixels(reinterpret_cast<lgfx::rgb565_t*>(px), w * h);
  tft.endWrite();
  lv_display_flush_ready(d);
}

void touch_cb(lv_indev_t*, lv_indev_data_t* data) {
  uint16_t x, y;
  if (tft.getTouch(&x, &y)) {
    if (dimmed) {
      display_set_dimmed(false);
      wake_swallow = true;
    }
    last_activity = millis();
    if (wake_swallow) {
      data->state = LV_INDEV_STATE_RELEASED;
      return;
    }
    data->point.x = x;
    data->point.y = y;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    wake_swallow = false;
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

uint32_t tick_cb() { return millis(); }

}  // namespace

void display_calibrate_touch() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(lgfx::middle_center);
  tft.setFont(&fonts::Font2);
  tft.drawString("Touch calibration", SCREEN_W / 2, SCREEN_H / 2 - 12);
  tft.drawString("Tap each arrow as it appears", SCREEN_W / 2, SCREEN_H / 2 + 10);
  uint16_t cal[8];
  tft.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 18);
  settings_set_touch_cal(cal);
  tft.setTouchCalibrate(cal);
  tft.fillScreen(TFT_BLACK);
}

void display_init() {
  // The CYD's RGB LED is active-low; keep it off.
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  digitalWrite(PIN_LED_R, HIGH);
  digitalWrite(PIN_LED_G, HIGH);
  digitalWrite(PIN_LED_B, HIGH);

  tft.init();
  tft.setRotation(g_settings.flip_screen ? 3 : 1);  // landscape, USB on the right (left when flipped)
  tft.setBrightness(BRIGHTNESS_ON);
  tft.fillScreen(TFT_BLACK);

  uint16_t cal[8];
  if (settings_get_touch_cal(cal)) {
    tft.setTouchCalibrate(cal);
  } else {
    display_calibrate_touch();
  }

  lv_init();
  lv_tick_set_cb(tick_cb);

  disp = lv_display_create(SCREEN_W, SCREEN_H);
  const size_t buf_size = SCREEN_W * BUF_LINES * 2;
  void* buf = heap_caps_malloc(buf_size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  lv_display_set_buffers(disp, buf, nullptr, buf_size, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush_cb);

  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_cb);

  last_activity = millis();
}

void display_set_flipped(bool flipped) {
  if (flipped != g_settings.flip_screen) settings_save_flip_screen(flipped);
  // LovyanGFX turns the touch coordinates with the picture; the calibration
  // is stored in panel coordinates, so it still fits.
  tft.setRotation(flipped ? 3 : 1);
  if (disp) {
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
  }
}

bool display_flipped() { return g_settings.flip_screen; }

void display_set_brightness(uint8_t level) { tft.setBrightness(level); }

lgfx::LGFX_Device& display_gfx() { return tft; }

bool display_touched() {
  uint16_t x, y;
  return tft.getTouch(&x, &y) > 0;
}

void display_swallow_touch() { wake_swallow = true; }

void display_note_activity() {
  last_activity = millis();
  if (dimmed) display_set_dimmed(false);
}

uint32_t display_idle_ms() { return millis() - last_activity; }

bool display_is_dimmed() { return dimmed; }

void display_set_dimmed(bool d, bool apply_brightness) {
  if (d == dimmed) return;
  dimmed = d;
  if (apply_brightness) tft.setBrightness(d ? BRIGHTNESS_DIM : BRIGHTNESS_ON);
}
