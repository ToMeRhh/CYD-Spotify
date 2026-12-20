#pragma once
#include <lvgl.h>

#include "../model.h"
#include "theme.h"

#define SEL(part, state) ((lv_style_selector_t)(part) | (lv_style_selector_t)(state))

enum class Screen : uint8_t { Setup, Now, Library, Devices, Settings };

void ui_go(Screen s);
Screen ui_current();

// Shared widgets
lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "");
lv_obj_t* ui_icon_button(lv_obj_t* parent, const char* icon, const lv_font_t* font, int size,
                         lv_event_cb_t cb, void* user = nullptr);
lv_obj_t* ui_header(lv_obj_t* scr, const char* title, lv_event_cb_t back_cb);
lv_obj_t* ui_list_row(lv_obj_t* list, const char* icon, lv_color_t tile, bool round_tile, const char* title,
                      const char* subtitle, lv_color_t subtitle_color);
void ui_toast(const char* msg);
lv_color_t ui_tile_color(const char* seed);
void ui_reset_style(lv_obj_t* obj);

// Screens
lv_obj_t* now_create();
void now_update_playback(const PlaybackState& pb);
void now_update_art(uint16_t* pixels, uint32_t color, bool clear);
void now_tick();
// The Now Playing widgets, for the native renderer's layout checks (tools/sim).
struct NowWidgets {
  lv_obj_t *art, *title, *suffix, *artist, *time, *seek, *seek_hit;
  lv_obj_t *like, *prev, *play, *next, *menu;
  lv_obj_t *overlay, *sheet, *tile_shuffle, *tile_repeat, *tile_devices, *tile_library, *sheet_device, *sheet_settings;
  lv_obj_t* clock;  // the time, top-right of the column
};
NowWidgets now_widgets();
// Closes the menu sheet at once, without animation.
void now_menu_close();

lv_obj_t* lib_create();
void lib_on_show();
void lib_on_hide();
void lib_update(int tab);

lv_obj_t* dev_create();
void dev_on_show();
void dev_update();
void dev_update_volume(const PlaybackState& pb);

lv_obj_t* set_create();
void set_on_show();
// The widgets of the Settings screen, for tools/sim.
struct SettingsWidgets {
  lv_obj_t *row_flip, *sw_flip, *row_web, *sw_web, *web_sub, *ip;
};
SettingsWidgets set_widgets();

lv_obj_t* setup_create();
void setup_update();
