// Devices: volume for the active device and Spotify Connect device picker.
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* vol_row;
lv_obj_t* vol_slider;
lv_obj_t* list;
bool vol_dragging = false;

DeviceInfo shown[MAX_DEVICES];
uint8_t shown_count = 0;

void on_back(lv_event_t*) { ui_go(Screen::Now); }

void on_volume(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_PRESSED) vol_dragging = true;
  if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) {
    vol_dragging = false;
    net_send(Cmd::Volume, lv_slider_get_value(vol_slider));
  }
}

void on_vol_step(lv_event_t* e) {
  int step = (int)(intptr_t)lv_event_get_user_data(e);
  int v = constrain(lv_slider_get_value(vol_slider) + step, 0, 100);
  lv_slider_set_value(vol_slider, v, LV_ANIM_ON);
  net_send(Cmd::Volume, v);
}

void on_device(lv_event_t* e) {
  const DeviceInfo* d = (const DeviceInfo*)lv_event_get_user_data(e);
  if (d->active) {
    ui_go(Screen::Now);
    return;
  }
  net_send(Cmd::Transfer, 0, d->id);
  char msg[96];
  snprintf(msg, sizeof msg, "Switching to %s", d->name);
  ui_toast(msg);
}

const char* icon_for(const char* type) {
  if (!strcasecmp(type, "Computer")) return ICON_COMPUTER;
  if (!strcasecmp(type, "Smartphone") || !strcasecmp(type, "Tablet")) return ICON_SMARTPHONE;
  if (!strcasecmp(type, "TV")) return ICON_TV;
  if (!strcasecmp(type, "CastAudio") || !strcasecmp(type, "CastVideo")) return ICON_CAST;
  if (!strcasecmp(type, "Speaker") || !strcasecmp(type, "AVR") || !strcasecmp(type, "STB")) return ICON_SPEAKER;
  return ICON_SPEAKER_GROUP;
}

}  // namespace

lv_obj_t* dev_create() {
  scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, COL_BG, 0);
  lv_obj_set_scrollable(scr, false);
  ui_header(scr, "Devices", on_back);

  vol_row = lv_obj_create(scr);
  ui_reset_style(vol_row);
  lv_obj_set_size(vol_row, 304, 40);
  lv_obj_set_pos(vol_row, 8, 48);
  lv_obj_set_style_bg_color(vol_row, COL_SURFACE, 0);
  lv_obj_set_style_bg_opa(vol_row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(vol_row, 12, 0);
  lv_obj_set_scrollable(vol_row, false);

  lv_obj_t* down = ui_icon_button(vol_row, ICON_VOLUME_DOWN, &font_icons_24, 36, on_vol_step, (void*)(intptr_t)-10);
  lv_obj_align(down, LV_ALIGN_LEFT_MID, 2, 0);
  lv_obj_t* up = ui_icon_button(vol_row, ICON_VOLUME_UP, &font_icons_24, 36, on_vol_step, (void*)(intptr_t)10);
  lv_obj_align(up, LV_ALIGN_RIGHT_MID, -2, 0);

  vol_slider = lv_slider_create(vol_row);
  lv_obj_set_size(vol_slider, 200, 6);
  lv_obj_center(vol_slider);
  lv_slider_set_range(vol_slider, 0, 100);
  lv_obj_set_ext_click_area(vol_slider, 14);
  lv_obj_set_style_bg_color(vol_slider, lv_color_white(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(vol_slider, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_bg_color(vol_slider, COL_ACCENT, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(vol_slider, lv_color_white(), LV_PART_KNOB);
  lv_obj_set_style_pad_all(vol_slider, 4, LV_PART_KNOB);
  lv_obj_set_style_shadow_width(vol_slider, 0, LV_PART_KNOB);
  lv_obj_add_event_cb(vol_slider, on_volume, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(vol_slider, on_volume, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(vol_slider, on_volume, LV_EVENT_PRESS_LOST, nullptr);

  list = lv_obj_create(scr);
  ui_reset_style(list);
  lv_obj_set_size(list, SCREEN_W, SCREEN_H - 94);
  lv_obj_set_pos(list, 0, 94);
  lv_obj_set_style_pad_hor(list, 8, 0);
  lv_obj_set_style_pad_row(list, 2, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
  return scr;
}

void dev_on_show() {
  net_send(Cmd::LoadDevices);
  dev_update();
}

void dev_update_volume(const PlaybackState& pb) {
  bool show = pb.has_device && pb.device.supports_volume && pb.device.volume >= 0;
  lv_obj_set_style_opa(vol_row, show ? LV_OPA_COVER : LV_OPA_40, 0);
  if (show) lv_obj_set_clickable(vol_slider, true);
  else lv_obj_set_clickable(vol_slider, false);
  if (show && !vol_dragging) lv_slider_set_value(vol_slider, pb.device.volume, LV_ANIM_OFF);
}

void dev_update() {
  bool loading;
  {
    ModelGuard g;
    shown_count = g_model.device_count;
    memcpy(shown, g_model.devices, sizeof(DeviceInfo) * shown_count);
    loading = g_model.devices_loading;
  }
  lv_obj_clean(list);
  if (!shown_count) {
    lv_obj_t* l = ui_label(list, &font_text_14, COL_TEXT2,
                           loading ? "Looking for devices\xE2\x80\xA6"
                                   : "No devices found.\nOpen Spotify on a phone,\ncomputer or speaker.");
    lv_obj_set_width(l, lv_pct(100));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(l, 30, 0);
    return;
  }
  for (int i = 0; i < shown_count; ++i) {
    const DeviceInfo& d = shown[i];
    const char* sub = d.active ? "Listening on this device" : (d.restricted ? "Unavailable" : d.type);
    lv_obj_t* row = ui_list_row(list, icon_for(d.type), d.active ? COL_ACCENT : COL_SURFACE2, false, d.name, sub,
                                d.active ? COL_ACCENT : COL_TEXT2);
    if (d.restricted) lv_obj_set_style_opa(row, LV_OPA_50, 0);
    else lv_obj_add_event_cb(row, on_device, LV_EVENT_CLICKED, (void*)&shown[i]);
  }
}
