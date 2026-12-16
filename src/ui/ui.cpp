#include "ui.h"

#include "../display.h"
#include "ui_internal.h"

namespace {

lv_obj_t* screens[5];
Screen current = Screen::Setup;

lv_obj_t* toast_box = nullptr;
lv_obj_t* toast_label = nullptr;
lv_timer_t* toast_timer = nullptr;

// last seen model versions
uint32_t seen_status = UINT32_MAX, seen_pb = UINT32_MAX, seen_art = UINT32_MAX, seen_toast = 0,
         seen_dev = UINT32_MAX;
uint32_t seen_lib[LIB_TAB_COUNT] = {UINT32_MAX, UINT32_MAX, UINT32_MAX};
uint32_t last_tick = 0;

void toast_hide_cb(lv_timer_t*) {
  lv_obj_fade_out(toast_box, 250, 0);
  toast_timer = nullptr;
}

}  // namespace

// ---------------------------------------------------------------------------
// Shared widgets
// ---------------------------------------------------------------------------

void ui_reset_style(lv_obj_t* o) {
  lv_obj_remove_style_all(o);
}

lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* ui_icon_button(lv_obj_t* parent, const char* icon, const lv_font_t* font, int size, lv_event_cb_t cb,
                         void* user) {
  lv_obj_t* b = lv_obj_create(parent);
  ui_reset_style(b);
  lv_obj_set_size(b, size, size);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, lv_color_white(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_STATE_PRESSED);
  lv_obj_set_clickable(b, true);
  lv_obj_set_scrollable(b, false);
  lv_obj_set_ext_click_area(b, 6);
  lv_obj_t* l = ui_label(b, font, COL_TEXT, icon);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

lv_obj_t* ui_header(lv_obj_t* scr, const char* title, lv_event_cb_t back_cb) {
  lv_obj_t* back = ui_icon_button(scr, ICON_ARROW_BACK, &font_icons_24, 40, back_cb);
  lv_obj_set_pos(back, 4, 4);
  if (title) {
    lv_obj_t* t = ui_label(scr, &font_text_20b, COL_TEXT, title);
    lv_obj_set_pos(t, 50, 12);
  }
  return back;
}

lv_color_t ui_tile_color(const char* seed) {
  // Muted, pleasant tile colours picked by a string hash.
  static const uint32_t palette[] = {0x4F46E5, 0x0E7490, 0xB45309, 0x9D174D, 0x047857,
                                     0x6D28D9, 0x1D4ED8, 0xBE123C, 0x0F766E, 0x7C2D12};
  uint32_t h = 2166136261u;
  for (const char* p = seed; p && *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
  return lv_color_hex(palette[h % (sizeof(palette) / sizeof(palette[0]))]);
}

lv_obj_t* ui_list_row(lv_obj_t* list, const char* icon, lv_color_t tile, bool round_tile, const char* title,
                      const char* subtitle, lv_color_t subtitle_color) {
  lv_obj_t* row = lv_obj_create(list);
  ui_reset_style(row);
  lv_obj_set_size(row, lv_pct(100), 50);
  lv_obj_set_style_radius(row, 10, 0);
  lv_obj_set_style_bg_color(row, COL_SURFACE2, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_clickable(row, true);
  lv_obj_set_scrollable(row, false);
  lv_obj_set_scroll_on_focus(row, true);

  lv_obj_t* t = lv_obj_create(row);
  ui_reset_style(t);
  lv_obj_set_size(t, 40, 40);
  lv_obj_align(t, LV_ALIGN_LEFT_MID, 4, 0);
  lv_obj_set_style_radius(t, round_tile ? LV_RADIUS_CIRCLE : 8, 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(t, tile, 0);
  lv_obj_set_style_bg_grad_color(t, lv_color_darken(tile, LV_OPA_40), 0);
  lv_obj_set_style_bg_grad_dir(t, LV_GRAD_DIR_VER, 0);
  lv_obj_set_clickable(t, false);
  lv_obj_t* ic = ui_label(t, &font_icons_24, lv_color_white(), icon);
  lv_obj_set_style_text_opa(ic, LV_OPA_90, 0);
  lv_obj_center(ic);

  lv_obj_t* l1 = ui_label(row, &font_text_14b, COL_TEXT, title);
  lv_label_set_long_mode(l1, LV_LABEL_LONG_DOT);
  lv_obj_set_width(l1, 236);
  lv_obj_set_height(l1, 18);
  lv_obj_set_pos(l1, 54, subtitle && *subtitle ? 6 : 16);
  if (subtitle && *subtitle) {
    lv_obj_t* l2 = ui_label(row, &font_text_12, subtitle_color, subtitle);
    lv_label_set_long_mode(l2, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l2, 236);
    lv_obj_set_height(l2, 16);
    lv_obj_set_pos(l2, 54, 26);
  }
  return row;
}

void ui_toast(const char* msg) {
  if (!toast_box) {
    toast_box = lv_obj_create(lv_layer_top());
    ui_reset_style(toast_box);
    lv_obj_set_size(toast_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(toast_box, 296, 0);
    lv_obj_set_style_bg_color(toast_box, lv_color_hex(0xF2F2F5), 0);
    lv_obj_set_style_bg_opa(toast_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(toast_box, 12, 0);
    lv_obj_set_style_pad_hor(toast_box, 14, 0);
    lv_obj_set_style_pad_ver(toast_box, 8, 0);
    lv_obj_set_clickable(toast_box, false);
    lv_obj_align(toast_box, LV_ALIGN_BOTTOM_MID, 0, -46);
    toast_label = ui_label(toast_box, &font_text_14, lv_color_hex(0x111114), "");
    lv_label_set_long_mode(toast_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_max_width(toast_label, 268, 0);
    lv_obj_set_width(toast_label, LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(toast_label, LV_TEXT_ALIGN_CENTER, 0);
  }
  lv_label_set_text(toast_label, msg);
  lv_obj_update_layout(toast_box);
  lv_obj_align(toast_box, LV_ALIGN_BOTTOM_MID, 0, -46);
  lv_anim_delete(toast_box, nullptr);
  lv_obj_set_style_opa(toast_box, LV_OPA_COVER, 0);
  lv_obj_set_hidden(toast_box, false);
  lv_obj_fade_in(toast_box, 150, 0);
  if (toast_timer) lv_timer_delete(toast_timer);
  toast_timer = lv_timer_create(toast_hide_cb, 2600, nullptr);
  lv_timer_set_repeat_count(toast_timer, 1);
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------

Screen ui_current() { return current; }

void ui_go(Screen s) {
  if (s == current) return;
  lv_screen_load_anim_t anim = LV_SCR_LOAD_ANIM_FADE_IN;
  auto side = [](Screen x) { return x == Screen::Library || x == Screen::Devices || x == Screen::Settings; };
  if (current == Screen::Now && side(s)) anim = LV_SCR_LOAD_ANIM_MOVE_LEFT;
  if (side(current) && s == Screen::Now) anim = LV_SCR_LOAD_ANIM_MOVE_RIGHT;
  if (current == Screen::Library) lib_on_hide();
  current = s;
  if (s == Screen::Library) lib_on_show();
  if (s == Screen::Devices) dev_on_show();
  if (s == Screen::Settings) set_on_show();
  lv_screen_load_anim(screens[(int)s], anim, 220, 0, false);
}

// ---------------------------------------------------------------------------
// Init / update
// ---------------------------------------------------------------------------

void ui_repaint() {
  now_menu_close();  // never wake from the screensaver into an open menu
  lv_obj_invalidate(lv_screen_active());
  lv_obj_invalidate(lv_layer_top());
}

void ui_resume_now_playing() {
  now_menu_close();
  // Never override the setup / re-link screen.
  if (current != Screen::Setup && current != Screen::Now) {
    if (current == Screen::Library) lib_on_hide();
    current = Screen::Now;
    lv_screen_load(screens[(int)Screen::Now]);
  }
  ui_repaint();
}

void ui_init() {
  lv_display_t* d = lv_display_get_default();
  lv_theme_t* th = lv_theme_default_init(d, COL_ACCENT, COL_ACCENT, true, &font_text_14);
  lv_display_set_theme(d, th);

  screens[(int)Screen::Setup] = setup_create();
  screens[(int)Screen::Now] = now_create();
  screens[(int)Screen::Library] = lib_create();
  screens[(int)Screen::Devices] = dev_create();
  screens[(int)Screen::Settings] = set_create();
  lv_screen_load(screens[(int)Screen::Setup]);
  current = Screen::Setup;
}

void ui_update() {
  // Snapshot what changed while holding the lock; apply widgets afterwards.
  bool status_changed = false, pb_changed = false, dev_changed = false, toast_changed = false;
  bool lib_changed[LIB_TAB_COUNT] = {false, false, false};
  bool art_changed = false;
  uint16_t* art_px = nullptr;
  uint32_t art_color = 0;
  bool art_clear = false;
  static PlaybackState pb;
  char toast[96];
  AppPhase phase;
  {
    ModelGuard g;
    phase = g_model.phase;
    if (g_model.v_status != seen_status) seen_status = g_model.v_status, status_changed = true;
    if (g_model.v_playback != seen_pb) {
      seen_pb = g_model.v_playback;
      pb = g_model.pb;
      pb_changed = true;
    }
    if (g_model.v_art != seen_art) {
      seen_art = g_model.v_art;
      art_px = g_model.art_pending;
      g_model.art_pending = nullptr;
      // Claimed in the same step as taken, so the net task never writes into
      // the art buffer while we're about to show it.
      if (art_px) g_model.art_on_screen = true;
      art_color = g_model.art_color_pending;
      art_clear = g_model.art_clear_pending;
      art_changed = true;
    }
    for (int i = 0; i < LIB_TAB_COUNT; ++i)
      if (g_model.v_lib[i] != seen_lib[i]) seen_lib[i] = g_model.v_lib[i], lib_changed[i] = true;
    if (g_model.v_devices != seen_dev) seen_dev = g_model.v_devices, dev_changed = true;
    if (g_model.v_toast != seen_toast) {
      seen_toast = g_model.v_toast;
      SCOPY(toast, g_model.toast);
      toast_changed = true;
    }
  }

  if (status_changed) {
    if (phase == AppPhase::Ready) {
      if (current == Screen::Setup) ui_go(Screen::Now);
    } else {
      setup_update();
      if (current != Screen::Setup) ui_go(Screen::Setup);
    }
  }
  if (pb_changed) {
    now_update_playback(pb);
    dev_update_volume(pb);
  }
  if (art_changed && (art_px || art_clear)) {
    now_update_art(art_px, art_color, art_clear);
    ModelGuard g;
    g_model.art_on_screen = ui_now_art() != nullptr;
  }
  for (int i = 0; i < LIB_TAB_COUNT; ++i)
    if (lib_changed[i]) lib_update(i);
  if (dev_changed) dev_update();
  if (toast_changed && toast[0]) ui_toast(toast);

  uint32_t now = lv_tick_get();
  if (now - last_tick >= 250) {
    last_tick = now;
    now_tick();
  }
}
