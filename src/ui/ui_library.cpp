// Library: "For you" (Liked Songs, On Repeat mix, recently played contexts
// including Spotify mixes/radios, top artists), Playlists and Albums.
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* tabs[LIB_TAB_COUNT];
lv_obj_t* list;
int active_tab = 0;
bool visible = false;  // rows exist only while the Library screen is up (RAM)
lv_timer_t* clear_timer = nullptr;

const char* TAB_NAMES[LIB_TAB_COUNT] = {"For you", "Playlists", "Albums"};

// The rows keep a pointer into this snapshot (stable until the next rebuild).
LibList shown;

void on_back(lv_event_t*) { ui_go(Screen::Now); }

void style_tabs() {
  for (int i = 0; i < LIB_TAB_COUNT; ++i) {
    bool on = i == active_tab;
    lv_obj_set_style_bg_color(tabs[i], on ? lv_color_white() : COL_SURFACE2, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(tabs[i], 0), on ? lv_color_hex(0x0E0E10) : COL_TEXT, 0);
  }
}

void on_tab(lv_event_t* e) {
  int t = (int)(intptr_t)lv_event_get_user_data(e);
  bool again = t == active_tab;
  active_tab = t;
  style_tabs();
  // Tapping the active tab again forces a refresh.
  net_send(Cmd::LoadLibrary, t, nullptr, again ? 1 : 0);
  lib_update(t);
  lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
}

void on_row(lv_event_t* e) {
  const LibItem* it = (const LibItem*)lv_event_get_user_data(e);
  net_send(Cmd::PlayItem, (int32_t)it->kind, it->uri);
  char msg[96];
  snprintf(msg, sizeof msg, "Playing %s", it->title);
  ui_toast(msg);
  ui_go(Screen::Now);
}

void on_retry(lv_event_t*) { net_send(Cmd::LoadLibrary, active_tab, nullptr, 1); }

const char* icon_for(ItemKind k) {
  switch (k) {
    case ItemKind::Liked: return ICON_FAVORITE;
    case ItemKind::TopMix: return ICON_GRAPHIC_EQ;
    case ItemKind::Album: return ICON_ALBUM;
    case ItemKind::Artist: return ICON_PERSON;
    default: return ICON_QUEUE_MUSIC;
  }
}

void center_message(const char* text, bool retry) {
  lv_obj_t* box = lv_obj_create(list);
  ui_reset_style(box);
  lv_obj_set_size(box, lv_pct(100), 150);
  lv_obj_t* l = ui_label(box, &font_text_14, COL_TEXT2, text);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(l);
  if (retry) {
    lv_obj_set_clickable(box, true);
    lv_obj_add_event_cb(box, on_retry, LV_EVENT_CLICKED, nullptr);
  }
}

}  // namespace

lv_obj_t* lib_create() {
  scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, COL_BG, 0);
  lv_obj_set_scrollable(scr, false);
  ui_header(scr, nullptr, on_back);

  lv_obj_t* bar = lv_obj_create(scr);
  ui_reset_style(bar);
  lv_obj_set_size(bar, 264, 32);
  lv_obj_set_pos(bar, 50, 8);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, 6, 0);
  lv_obj_set_scrollable(bar, false);
  for (int i = 0; i < LIB_TAB_COUNT; ++i) {
    lv_obj_t* p = lv_obj_create(bar);
    ui_reset_style(p);
    lv_obj_set_size(p, LV_SIZE_CONTENT, 30);
    lv_obj_set_style_pad_hor(p, 13, 0);
    lv_obj_set_style_radius(p, 15, 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_clickable(p, true);
    lv_obj_set_ext_click_area(p, 4);
    lv_obj_t* l = ui_label(p, &font_text_14b, COL_TEXT, TAB_NAMES[i]);
    lv_obj_center(l);
    lv_obj_add_event_cb(p, on_tab, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    tabs[i] = p;
  }
  style_tabs();

  list = lv_obj_create(scr);
  ui_reset_style(list);
  lv_obj_set_size(list, SCREEN_W, SCREEN_H - 48);
  lv_obj_set_pos(list, 0, 48);
  lv_obj_set_style_pad_hor(list, 8, 0);
  lv_obj_set_style_pad_bottom(list, 8, 0);
  lv_obj_set_style_pad_row(list, 2, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_style_bg_color(list, lv_color_white(), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(list, LV_OPA_30, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
  return scr;
}

void lib_on_show() {
  visible = true;
  if (clear_timer) {
    lv_timer_delete(clear_timer);
    clear_timer = nullptr;
  }
  net_send(Cmd::LoadLibrary, active_tab);
  lib_update(active_tab);
}

void lib_on_hide() {
  if (!visible) return;
  visible = false;
  // Free the rows (several KB each screenful) once the slide-out animation is over.
  if (!clear_timer) {
    clear_timer = lv_timer_create(
        [](lv_timer_t*) {
          clear_timer = nullptr;
          if (!visible) lv_obj_clean(list);
        },
        400, nullptr);
    lv_timer_set_repeat_count(clear_timer, 1);
  }
}

void lib_update(int tab) {
  if (!visible || tab != active_tab) return;
  bool loading, error;
  {
    ModelGuard g;
    shown = g_model.lib[tab];
  }
  loading = shown.loading;
  error = shown.error;

  lv_obj_clean(list);
  if (shown.count == 0) {
    if (loading || !shown.loaded_at) {
      lv_obj_t* box = lv_obj_create(list);
      ui_reset_style(box);
      lv_obj_set_size(box, lv_pct(100), 150);
      lv_obj_t* sp = lv_spinner_create(box);
      lv_obj_set_size(sp, 32, 32);
      lv_obj_set_style_arc_width(sp, 3, LV_PART_MAIN);
      lv_obj_set_style_arc_width(sp, 3, LV_PART_INDICATOR);
      lv_obj_set_style_arc_color(sp, COL_SURFACE2, LV_PART_MAIN);
      lv_obj_set_style_arc_color(sp, COL_ACCENT, LV_PART_INDICATOR);
      lv_obj_center(sp);
      if (error && !loading) center_message("Couldn't load.\nTap to retry.", true);
    } else if (error) {
      center_message("Couldn't load.\nTap to retry.", true);
    } else {
      center_message(tab == (int)LibTab::Albums ? "No saved albums yet" : "Nothing here yet", false);
    }
    return;
  }

  for (int i = 0; i < shown.count; ++i) {
    const LibItem& it = shown.items[i];
    if (it.kind == ItemKind::Section) {
      lv_obj_t* h = ui_label(list, &font_text_14b, COL_TEXT, it.title);
      lv_obj_set_style_pad_top(h, 10, 0);
      lv_obj_set_style_pad_bottom(h, 4, 0);
      lv_obj_set_style_pad_left(h, 4, 0);
      continue;
    }
    lv_color_t tile;
    if (it.kind == ItemKind::Liked) tile = lv_color_hex(0x5B3FD9);
    else if (it.kind == ItemKind::TopMix) tile = lv_color_hex(0x0F8A4C);
    else tile = ui_tile_color(it.uri);
    lv_obj_t* row = ui_list_row(list, icon_for(it.kind), tile, it.kind == ItemKind::Artist, it.title, it.subtitle,
                                COL_TEXT2);
    lv_obj_add_event_cb(row, on_row, LV_EVENT_CLICKED, (void*)&shown.items[i]);
  }
}
