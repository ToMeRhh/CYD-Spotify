#include "display.h"

#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lvgl.h>

#include "config.h"
#include "settings.h"

namespace {

class LGFX : public lgfx::LGFX_Device {
#if defined(CYD_PANEL_ST7789)
  lgfx::Panel_ST7789 panel_;
#else
  lgfx::Panel_ILI9341 panel_;
#endif
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
  lgfx::Touch_XPT2046 touch_;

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
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;  // VSPI, separate pins from the panel
      cfg.freq = 1000000;
      cfg.pin_sclk = PIN_TOUCH_SCLK;
      cfg.pin_mosi = PIN_TOUCH_MOSI;
      cfg.pin_miso = PIN_TOUCH_MISO;
      cfg.pin_cs = PIN_TOUCH_CS;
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

constexpr int BUF_LINES = 30;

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
  tft.setRotation(1);  // landscape, USB on the right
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

void display_set_brightness(uint8_t level) { tft.setBrightness(level); }

void display_note_activity() {
  last_activity = millis();
  if (dimmed) display_set_dimmed(false);
}

uint32_t display_idle_ms() { return millis() - last_activity; }

bool display_is_dimmed() { return dimmed; }

void display_set_dimmed(bool d) {
  if (d == dimmed) return;
  dimmed = d;
  tft.setBrightness(d ? BRIGHTNESS_DIM : BRIGHTNESS_ON);
}
