#pragma once
#include <lvgl.h>

LV_FONT_DECLARE(font_text_12)
LV_FONT_DECLARE(font_text_14)
LV_FONT_DECLARE(font_text_14b)
LV_FONT_DECLARE(font_text_17b)
LV_FONT_DECLARE(font_text_20b)
LV_FONT_DECLARE(font_text_24b)
LV_FONT_DECLARE(font_text_28b)
LV_FONT_DECLARE(font_icons_18)
LV_FONT_DECLARE(font_icons_24)
LV_FONT_DECLARE(font_icons_32)

// Palette
#define COL_BG        lv_color_hex(0x0E0E10)
#define COL_SURFACE   lv_color_hex(0x1A1A1E)
#define COL_SURFACE2  lv_color_hex(0x2A2A30)
#define COL_TEXT      lv_color_hex(0xFFFFFF)
#define COL_TEXT2     lv_color_hex(0xB3B3BA)
#define COL_TEXT3     lv_color_hex(0x6E6E76)
#define COL_ACCENT    lv_color_hex(0x1ED760)
#define COL_ERROR     lv_color_hex(0xFF8A8A)

// Material Icons Round (see tools/gen_fonts.sh for the code point list)
#define ICON_PLAY            "\xEE\x80\xB7"
#define ICON_PAUSE           "\xEE\x80\xB4"
#define ICON_SKIP_NEXT       "\xEE\x81\x84"
#define ICON_SKIP_PREVIOUS   "\xEE\x81\x85"
#define ICON_SHUFFLE         "\xEE\x81\x83"
#define ICON_REPEAT          "\xEE\x81\x80"
#define ICON_REPEAT_ONE      "\xEE\x81\x81"
#define ICON_FAVORITE        "\xEE\xA1\xBD"
#define ICON_FAVORITE_BORDER "\xEE\xA1\xBE"
#define ICON_ARROW_BACK      "\xEE\x97\x84"
#define ICON_LIBRARY         "\xEE\x80\xB0"
#define ICON_SPEAKER         "\xEE\x8C\xAD"
#define ICON_DEVICES         "\xEE\x86\xB1"
#define ICON_VOLUME_UP       "\xEE\x81\x90"
#define ICON_VOLUME_DOWN     "\xEE\x81\x8D"
#define ICON_SMARTPHONE      "\xEE\x8C\xAC"
#define ICON_COMPUTER        "\xEE\x8C\x8A"
#define ICON_TV              "\xEE\x8C\xB3"
#define ICON_SPEAKER_GROUP   "\xEE\x8C\xAE"
#define ICON_WIFI            "\xEE\x98\xBE"
#define ICON_CHECK           "\xEE\x97\x8A"
#define ICON_ALBUM           "\xEE\x80\x99"
#define ICON_PERSON          "\xEE\x9F\xBD"
#define ICON_MUSIC_NOTE      "\xEE\x90\x85"
#define ICON_HISTORY         "\xEE\xA2\x89"
#define ICON_GRAPHIC_EQ      "\xEE\x86\xB8"
#define ICON_CAST            "\xEE\x8C\x87"
#define ICON_QUEUE_MUSIC     "\xEE\x80\xBD"
#define ICON_MORE_HORIZ      "\xEE\x97\x93"
#define ICON_SETTINGS        "\xEE\xA2\xB8"
#define ICON_SCREEN_ROTATION "\xEE\x87\x81"
#define ICON_LANGUAGE        "\xEE\xA2\x94"
