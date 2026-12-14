#pragma once

// ---------------------------------------------------------------------------
// Hardware: ESP32-2432S028 ("Cheap Yellow Display")
// ---------------------------------------------------------------------------
#define PIN_TFT_SCLK 14
#define PIN_TFT_MOSI 13
#define PIN_TFT_MISO 12
#define PIN_TFT_CS   15
#define PIN_TFT_DC   2
#define PIN_TFT_BL   21

#define PIN_TOUCH_SCLK 25
#define PIN_TOUCH_MOSI 32
#define PIN_TOUCH_MISO 39
#define PIN_TOUCH_CS   33
#define PIN_TOUCH_IRQ  36

// microSD slot (uses the SPI3/VSPI peripheral)
#define PIN_SD_SCLK 18
#define PIN_SD_MISO 19
#define PIN_SD_MOSI 23
#define PIN_SD_CS   5

#define PIN_LED_R 4
#define PIN_LED_G 16
#define PIN_LED_B 17
#define PIN_BOOT_BTN 0

#define SCREEN_W 320
#define SCREEN_H 240

// Raw XPT2046 calibration. These fit most boards; tweak if taps land off-target.
#define TOUCH_X_MIN 300
#define TOUCH_X_MAX 3900
#define TOUCH_Y_MIN 250
#define TOUCH_Y_MAX 3800

// ---------------------------------------------------------------------------
// Behaviour
// ---------------------------------------------------------------------------
#define DEVICE_HOSTNAME      "cyd-spotify"
#define SETUP_AP_SSID        "CYD-Spotify"
#define DEFAULT_REDIRECT_URI "http://127.0.0.1:8888/callback"

#define POLL_ACTIVE_MS     2000   // poll interval while the screen is on
#define POLL_IDLE_MS       8000   // poll interval while dimmed
#define DIM_AFTER_MS       90000  // dim the backlight after this long with nothing playing / no touch
#define BRIGHTNESS_ON      255
#define BRIGHTNESS_DIM     18

#define ART_SIZE           150    // album art edge length in pixels

#define PHOTO_MAX_BYTES    (120 * 1024)  // per uploaded photo (the web page makes ~30-60 KB)
#define PHOTO_MAX_COUNT    200
#define PHOTO_DIR          "/photos"

#define SPOTIFY_SCOPES \
  "user-read-playback-state user-modify-playback-state user-read-currently-playing " \
  "user-read-recently-played user-top-read user-library-read user-library-modify " \
  "playlist-read-private playlist-read-collaborative"
