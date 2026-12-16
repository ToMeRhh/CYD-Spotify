// Settings (from the gear on the Now Playing menu sheet): flip the screen,
// switch the configuration web page on or off, and show the device's address.
#include "../display.h"
#include "../net.h"
#include "config.h"
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* row_flip;
lv_obj_t* sw_flip;
lv_obj_t* row_web;
lv_obj_t* sw_web;
lv_obj_t* web_sub;
lv_obj_t* ip_value;
lv_obj_t* ip_sub;

char ip[16];
char ssid[33];

const int CARD_X = 8, CARD_Y = 48, CARD_W = 304, ROW_H = 52;

void set_switch(lv_obj_t* sw, bool on);

void on_back(lv_event_t*) { ui_go(Screen::Now); }

void update_web_sub() {
  char buf[48];
  if (lv_obj_has_state(sw_web, LV_STATE_CHECKED)) {
    snprintf(buf, sizeof buf, "On at http://%s", ip[0] ? ip : DEVICE_HOSTNAME ".local");
    lv_label_set_text(web_sub, buf);
  } else {
    lv_label_set_text(web_sub, "Off");
  }
}

// The whole row toggles its switch: a bigger target than the switch itself.
void on_row(lv_event_t* e) {
  lv_obj_t* sw = (lv_obj_t*)lv_event_get_user_data(e);
  bool on = !lv_obj_has_state(sw, LV_STATE_CHECKED);
  set_switch(sw, on);
  if (sw == sw_flip) {
    display_set_flipped(on);
  } else {
    net_set_web_enabled(on);
    update_web_sub();
  }
}

lv_obj_t* make_row(lv_obj_t* card, int index, const char* icon, const char* title, lv_obj_t** sub) {
  lv_obj_t* row = lv_obj_create(card);
  ui_reset_style(row);
  lv_obj_set_size(row, CARD_W, ROW_H);
  lv_obj_set_pos(row, 0, index * ROW_H);
  lv_obj_set_style_bg_color(row, COL_SURFACE2, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_scrollable(row, false);
  if (index > 0) {
    // Divider along the top edge
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, COL_SURFACE2, 0);
  }

  lv_obj_t* ic = ui_label(row, &font_icons_24, COL_TEXT2, icon);
  lv_obj_align(ic, LV_ALIGN_LEFT_MID, 12, 0);

  lv_obj_t* t = ui_label(row, &font_text_14b, COL_TEXT, title);
  lv_obj_set_pos(t, 48, 8);

  *sub = ui_label(row, &font_text_12, COL_TEXT2, "");
  lv_label_set_long_mode(*sub, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(*sub, 180, 16);
  lv_obj_set_pos(*sub, 48, 28);
  return row;
}

// A switch drawn from two plain objects (LV_USE_SWITCH is off to save flash).
// The track carries LV_STATE_CHECKED; set_switch() moves the knob.
void set_switch(lv_obj_t* sw, bool on) {
  lv_obj_set_state(sw, LV_STATE_CHECKED, on);
  lv_obj_align(lv_obj_get_child(sw, 0), on ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID, on ? -3 : 3, 0);
}

lv_obj_t* make_switch(lv_obj_t* row) {
  lv_obj_t* sw = lv_obj_create(row);
  ui_reset_style(sw);
  lv_obj_set_size(sw, 44, 24);
  lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -12, 0);
  lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(sw, lv_color_hex(0x3A3A42), 0);
  lv_obj_set_style_bg_color(sw, COL_ACCENT, LV_STATE_CHECKED);
  lv_obj_set_scrollable(sw, false);
  lv_obj_set_clickable(sw, false);  // the row handles the tap

  lv_obj_t* knob = lv_obj_create(sw);
  ui_reset_style(knob);
  lv_obj_set_size(knob, 18, 18);
  lv_obj_set_style_radius(knob, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(knob, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(knob, lv_color_white(), 0);
  lv_obj_set_clickable(knob, false);
  set_switch(sw, false);

  lv_obj_add_event_cb(row, on_row, LV_EVENT_CLICKED, sw);
  lv_obj_set_clickable(row, true);
  return sw;
}

}  // namespace

lv_obj_t* set_create() {
  scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, COL_BG, 0);
  lv_obj_set_scrollable(scr, false);
  ui_header(scr, "Settings", on_back);

  lv_obj_t* card = lv_obj_create(scr);
  ui_reset_style(card);
  lv_obj_set_size(card, CARD_W, ROW_H * 3);
  lv_obj_set_pos(card, CARD_X, CARD_Y);
  lv_obj_set_style_bg_color(card, COL_SURFACE, 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(card, 12, 0);
  lv_obj_set_style_clip_corner(card, true, 0);
  lv_obj_set_scrollable(card, false);

  lv_obj_t* flip_sub;
  row_flip = make_row(card, 0, ICON_SCREEN_ROTATION, "Flip screen", &flip_sub);
  lv_label_set_text(flip_sub, "Turn the picture upside down");
  sw_flip = make_switch(row_flip);

  row_web = make_row(card, 1, ICON_LANGUAGE, "Web settings page", &web_sub);
  sw_web = make_switch(row_web);

  lv_obj_t* ip_row = make_row(card, 2, ICON_WIFI, "IP address", &ip_sub);
  lv_obj_set_size(ip_sub, 150, 16);
  ip_value = ui_label(ip_row, &font_text_14b, COL_TEXT, "");
  lv_obj_align(ip_value, LV_ALIGN_RIGHT_MID, -12, 0);

  lv_obj_t* host = ui_label(scr, &font_text_12, COL_TEXT3, DEVICE_HOSTNAME ".local");
  lv_obj_align(host, LV_ALIGN_BOTTOM_MID, 0, -12);
  return scr;
}

// Reads the current values each time the screen opens.
void set_on_show() {
  {
    ModelGuard g;
    SCOPY(ip, g_model.ip);
    SCOPY(ssid, g_model.ssid);
  }
  set_switch(sw_flip, display_flipped());
  set_switch(sw_web, net_web_enabled());
  update_web_sub();
  lv_label_set_text(ip_value, ip[0] ? ip : "Not connected");
  char buf[48];
  snprintf(buf, sizeof buf, "Wi-Fi %s", ssid[0] ? ssid : "\xE2\x80\x94");
  lv_label_set_text(ip_sub, buf);
}

SettingsWidgets set_widgets() { return {row_flip, sw_flip, row_web, sw_web, web_sub, ip_value}; }
