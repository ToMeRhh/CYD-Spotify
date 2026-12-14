/**
 * LVGL v9 configuration for CYD-Spotify.
 * Only the options that differ from LVGL defaults are listed here;
 * everything else falls back to lv_conf_internal.h.
 */
#if 1
#ifndef LV_CONF_H
#define LV_CONF_H

/* Color */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565

/* Memory: use the C library heap (shared with WiFi/TLS) */
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

/* Rendering */
#define LV_DEF_REFR_PERIOD  16
#define LV_DPI_DEF          130
#define LV_USE_OS           LV_OS_NONE
#define LV_DRAW_SW_COMPLEX  1
#define LV_USE_DRAW_SW_ASM  LV_DRAW_SW_ASM_NONE
#define LV_DRAW_BUF_ALIGN   4
#define LV_USE_FLOAT        0
#define LV_CACHE_DEF_SIZE   0
#define LV_IMAGE_HEADER_CACHE_DEF_CNT 0

/* Logging / debug */
#define LV_USE_LOG          0
#define LV_USE_ASSERT_NULL          1
#define LV_USE_ASSERT_MALLOC        1
/* The default handler spins forever; restart instead so the device recovers. */
#define LV_ASSERT_HANDLER_INCLUDE   "lv_assert_hook.h"
#define LV_ASSERT_HANDLER           lv_assert_restart();
#define LV_DISABLE_ASSERT_HANDLER_INCLUDE_WARNING 1
#define LV_USE_ASSERT_STYLE         0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ           0
#define LV_USE_SYSMON       0
#define LV_USE_PERF_MONITOR 0

/* Fonts: custom Inter (+ Hebrew fallback) and Material Icons, see tools/gen_fonts.sh */
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(font_text_14)
#define LV_FONT_DEFAULT &font_text_14
#define LV_USE_FONT_COMPRESSED 0

/* Text */
#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_USE_BIDI 1
#define LV_BIDI_BASE_DIR_DEF LV_BASE_DIR_AUTO
#define LV_LABEL_LONG_TXT_HINT 1

/* Widgets we don't use */
#define LV_USE_CALENDAR   0
#define LV_USE_CHART      0
#define LV_USE_KEYBOARD   0
#define LV_USE_TEXTAREA   0
#define LV_USE_ROLLER     0
#define LV_USE_DROPDOWN   0
#define LV_USE_TABLE      0
#define LV_USE_TABVIEW    0
#define LV_USE_TILEVIEW   0
#define LV_USE_WIN        0
#define LV_USE_MENU       0
#define LV_USE_MSGBOX     0
#define LV_USE_SPINBOX    0
#define LV_USE_LED        0
#define LV_USE_LINE       0
#define LV_USE_SCALE      0
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_LIST       0
#define LV_USE_CHECKBOX   0
#define LV_USE_SWITCH     0
#define LV_USE_SPAN       0
#define LV_USE_ANIMIMG    0
#define LV_USE_CANVAS     1  /* required by QR code */
#define LV_USE_LOTTIE     0

/* Extras */
#define LV_USE_QRCODE 1
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 0
#define LV_THEME_DEFAULT_TRANSITION_TIME 80
#define LV_USE_THEME_SIMPLE 0

#endif /* LV_CONF_H */
#endif
