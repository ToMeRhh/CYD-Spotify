// Now Playing (layout A, sized for the 2.8" panel): album art with the track
// info beside it, a full-width seek bar, and a bottom row with like, centred
// prev / play / next, and a menu button.
#include "../clock_format.h"
#include "title_fit.h"
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* art_img;
lv_obj_t* art_placeholder;
lv_obj_t* title;
lv_obj_t* suffix;
lv_obj_t* artist;
lv_obj_t* t_time;
lv_obj_t* clock_lbl;  // top-right of the column; hidden while the time is unknown
lv_obj_t* btn_play;
lv_obj_t* play_icon;
lv_obj_t* btn_prev;
lv_obj_t* btn_next;
lv_obj_t* seek;
lv_obj_t* seek_hit;  // the seek bar's touch area, mostly above the bar
lv_obj_t* btn_like;
lv_obj_t* btn_menu;

// Menu sheet
lv_obj_t* overlay;
lv_obj_t* sheet;
lv_obj_t* tile_shuffle;
lv_obj_t* tile_repeat;
lv_obj_t* tile_devices;
lv_obj_t* tile_library;
lv_obj_t* sheet_device;
lv_obj_t* sheet_settings;
int32_t drag_from = 0, drag_dy = 0;
const int SHEET_Y = 96, SHEET_H = 144, SHEET_ANIM_MS = 200, DRAG_CLOSE_PX = 40, DRAG_SLOP_PX = 8;

lv_image_dsc_t art_dsc[2];
int art_slot = 0;
uint16_t* art_pixels = nullptr;  // owned; shown by art_img

PlaybackState pb;
bool seeking = false;
bool has_pb = false;
char shown_title[sizeof(PlaybackState::title)] = "\x01";  // the full title the column was laid out for
// What the column shows now, to lay it out again when the clock appears or goes.
char col_full[sizeof(PlaybackState::title)];
char col_artist[sizeof(PlaybackState::artist)];

// Right column geometry (see the design doc)
const int COL_X = 180, COL_W = 132, TIME_Y = 150;
const int COL_TOP = 8, COL_TOP_CLOCK = 26;  // the title starts lower while the clock shows
const int SUFFIX_H = 16, ARTIST_H = 19, GAP = 4;

lv_color_t tint_from = COL_BG, tint_to = COL_BG;
const lv_color_t TINT_IDLE = lv_color_hex(0x232329);

// --- helpers -----------------------------------------------------------------

void fmt_time(char* out, size_t n, uint32_t ms, bool minus) {
  uint32_t s = ms / 1000;
  if (s >= 3600)
    snprintf(out, n, "%s%u:%02u:%02u", minus ? "-" : "", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  else
    snprintf(out, n, "%s%u:%02u", minus ? "-" : "", (unsigned)(s / 60), (unsigned)(s % 60));
}

uint32_t current_progress() {
  if (!pb.has_item) return 0;
  uint32_t p = pb.progress_ms;
  if (pb.playing) p += lv_tick_get() - pb.stamp_ms;
  return pb.duration_ms ? min(p, pb.duration_ms) : p;
}

void set_icon(lv_obj_t* btn, const char* icon, lv_color_t color) {
  lv_obj_t* l = lv_obj_get_child(btn, 0);
  lv_label_set_text(l, icon);
  lv_obj_set_style_text_color(l, color, 0);
}

void tint_anim_cb(void*, int32_t v) {
  lv_color_t c = lv_color_mix(tint_to, tint_from, (uint8_t)v);
  lv_obj_set_style_bg_color(scr, c, 0);
}

void set_tint(lv_color_t c) {
  lv_anim_delete(&tint_to, nullptr);
  tint_from = lv_obj_get_style_bg_color(scr, LV_PART_MAIN);
  tint_to = c;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, &tint_to);  // not `scr`: screen-load animations delete the screen's anims
  lv_anim_set_exec_cb(&a, tint_anim_cb);
  lv_anim_set_values(&a, 0, 255);
  lv_anim_set_duration(&a, 450);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

// --- title column -------------------------------------------------------------

int col_top() { return clock_lbl && !lv_obj_has_flag(clock_lbl, LV_OBJ_FLAG_HIDDEN) ? COL_TOP_CLOCK : COL_TOP; }

// Lays out title, suffix and artist for `full` (a whole Spotify title or a placeholder).
void layout_column(const char* full, const char* artist_text) {
  if (full != col_full) SCOPY(col_full, full);
  if (artist_text != col_artist) SCOPY(col_artist, artist_text);
  const int top = col_top();
  TitleParts tp;
  title_split(full, &tp);
  const bool has_suffix = tp.suffix[0] != 0;
  const int avail = TIME_Y - GAP - top - (has_suffix ? SUFFIX_H + 2 : 0) - ARTIST_H - GAP;

  lv_obj_set_y(title, top);
  lv_label_set_text(title, tp.main);
  int i = title_pick_font(tp.main, TITLE_FONTS, 5, COL_W, avail, 0);
  if (i >= 0) {
    lv_obj_set_style_text_font(title, TITLE_FONTS[i], 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(title, LV_SIZE_CONTENT);
  } else {
    // Last resort: smallest size, as many lines as fit, "..." at the end.
    // (LVGL's scroll modes never wrap, so a wrapped title can't scroll.)
    lv_obj_set_style_text_font(title, TITLE_FONTS[4], 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(title, avail);
  }
  lv_obj_update_layout(title);
  int y = top + lv_obj_get_height(title) + GAP;

  lv_obj_set_hidden(suffix, !has_suffix);
  if (has_suffix) {
    lv_label_set_text(suffix, tp.suffix);
    lv_obj_set_y(suffix, y);
    y += SUFFIX_H + 2;
  }
  lv_label_set_text(artist, artist_text);
  lv_obj_set_y(artist, y);
}

// --- seek ---------------------------------------------------------------------

void seek_input(lv_event_code_t code) {
  bool release = code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST;
  if (release) lv_obj_remove_state(seek, LV_STATE_PRESSED);
  if (!pb.has_item || !pb.duration_ms) {
    if (release) seeking = false;  // the track may have ended mid-drag
    return;
  }
  if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int32_t x = p.x - lv_obj_get_x(seek);
    int32_t w = lv_obj_get_width(seek);
    int32_t v = x <= 0 ? 0 : x >= w ? 1000 : x * 1000 / w;
    lv_slider_set_value(seek, v, LV_ANIM_OFF);
    lv_obj_add_state(seek, LV_STATE_PRESSED);
    seeking = true;
    char buf[16];
    fmt_time(buf, sizeof buf, (uint64_t)pb.duration_ms * v / 1000, false);
    lv_label_set_text(t_time, buf);
  } else if (release) {
    seeking = false;
    uint32_t ms = (uint64_t)pb.duration_ms * lv_slider_get_value(seek) / 1000;
    pb.progress_ms = ms;
    pb.stamp_ms = lv_tick_get();
    net_send(Cmd::Seek, (int32_t)ms);
  }
}

void on_seek(lv_event_t* e) { seek_input(lv_event_get_code(e)); }

// --- events ------------------------------------------------------------------

void on_play(lv_event_t*) {
  // Optimistic feedback; the network task confirms or corrects it.
  pb.playing = !pb.playing;
  set_icon(btn_play, pb.playing ? ICON_PAUSE : ICON_PLAY, lv_color_hex(0x0E0E10));
  net_send(Cmd::PlayPause, pb.playing ? 1 : 0);  // the state the user now sees
}
void on_prev(lv_event_t*) { net_send(Cmd::Previous); }
void on_next(lv_event_t*) { net_send(Cmd::Next); }
void on_like(lv_event_t*) {
  if (!pb.has_item || pb.is_episode) return;
  set_icon(btn_like, pb.liked ? ICON_FAVORITE_BORDER : ICON_FAVORITE, pb.liked ? COL_TEXT2 : COL_ACCENT);
  pb.liked = !pb.liked;
  net_send(Cmd::ToggleLike);
}
// --- menu sheet ---------------------------------------------------------------

void update_tiles() {
  set_icon(tile_shuffle, ICON_SHUFFLE, pb.shuffle ? COL_ACCENT : COL_TEXT);
  set_icon(tile_repeat, pb.repeat == RepeatMode::Track ? ICON_REPEAT_ONE : ICON_REPEAT,
           pb.repeat == RepeatMode::Off ? COL_TEXT : COL_ACCENT);
  if (pb.has_device) {
    char buf[64];
    snprintf(buf, sizeof buf, "Playing on %s", pb.device.name);
    lv_label_set_text(sheet_device, buf);
  } else {
    lv_label_set_text(sheet_device, "No active device");
  }
  lv_obj_set_style_text_color(sheet_device, pb.has_device ? COL_ACCENT : COL_TEXT2, 0);
}

void sheet_y_cb(void* o, int32_t v) { lv_obj_set_y((lv_obj_t*)o, v); }

void sheet_closed_cb(lv_anim_t*) {
  lv_obj_set_hidden(sheet, true);
  lv_obj_set_hidden(overlay, true);
}

void sheet_slide(int32_t to, bool closing) {
  lv_anim_delete(sheet, sheet_y_cb);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, sheet);
  lv_anim_set_exec_cb(&a, sheet_y_cb);
  lv_anim_set_values(&a, lv_obj_get_y(sheet), to);
  lv_anim_set_duration(&a, SHEET_ANIM_MS);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  if (closing) lv_anim_set_completed_cb(&a, sheet_closed_cb);
  lv_anim_start(&a);
}

void menu_open() {
  update_tiles();
  lv_obj_set_y(sheet, SCREEN_H);
  lv_obj_set_hidden(overlay, false);
  lv_obj_set_hidden(sheet, false);
  lv_obj_fade_in(overlay, SHEET_ANIM_MS, 0);
  sheet_slide(SHEET_Y, false);
}

void on_menu(lv_event_t*) { menu_open(); }
void on_overlay(lv_event_t*) { sheet_slide(SCREEN_H, true); }

// Drag the sheet down to close it; a short drag springs back.
void on_sheet_drag(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  if (code == LV_EVENT_PRESSED) {
    lv_anim_delete(sheet, sheet_y_cb);
    drag_from = p.y;
    drag_dy = 0;
  } else if (code == LV_EVENT_PRESSING) {
    drag_dy = p.y > drag_from ? p.y - drag_from : 0;
    lv_obj_set_y(sheet, SHEET_Y + drag_dy);
  } else {  // released / press lost
    sheet_slide(drag_dy > DRAG_CLOSE_PX ? SCREEN_H : SHEET_Y, drag_dy > DRAG_CLOSE_PX);
  }
}

// A press that turned into a drag of the sheet is not a tap on the tile under it.
bool was_drag() { return drag_dy > DRAG_SLOP_PX; }

void on_shuffle(lv_event_t*) {
  if (was_drag()) return;
  pb.shuffle = !pb.shuffle;  // optimistic; the network task confirms or corrects it
  update_tiles();
  net_send(Cmd::ToggleShuffle);
}
void on_repeat(lv_event_t*) {
  if (was_drag()) return;
  pb.repeat = pb.repeat == RepeatMode::Off       ? RepeatMode::Context
              : pb.repeat == RepeatMode::Context ? RepeatMode::Track
                                                 : RepeatMode::Off;  // same order as net.cpp
  update_tiles();
  net_send(Cmd::CycleRepeat);
}
// The sheet stays open and slides away with the screen; it is reset when Now is unloaded.
void on_devices(lv_event_t*) {
  if (!was_drag()) ui_go(Screen::Devices);
}
void on_library(lv_event_t*) {
  if (!was_drag()) ui_go(Screen::Library);
}
void on_settings(lv_event_t*) {
  if (!was_drag()) ui_go(Screen::Settings);
}
void on_screen_change(lv_event_t*) { now_menu_close(); }

lv_obj_t* menu_tile(const char* icon, const char* text, int x, lv_event_cb_t cb) {
  lv_obj_t* t = lv_obj_create(sheet);
  ui_reset_style(t);
  lv_obj_set_size(t, 68, 76);
  lv_obj_set_pos(t, x, 118 - SHEET_Y);
  lv_obj_set_style_radius(t, 12, 0);
  lv_obj_set_style_bg_color(t, COL_SURFACE2, 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(t, lv_color_hex(0x3A3A42), LV_STATE_PRESSED);
  lv_obj_set_scrollable(t, false);
  lv_obj_set_clickable(t, true);
  lv_obj_add_flag(t, LV_OBJ_FLAG_EVENT_BUBBLE);  // so a drag that starts on a tile moves the sheet
  lv_obj_t* ic = ui_label(t, &font_icons_24, COL_TEXT, icon);
  lv_obj_align(ic, LV_ALIGN_CENTER, 0, -9);
  lv_obj_t* l = ui_label(t, &font_text_12, COL_TEXT2, text);
  lv_obj_align(l, LV_ALIGN_CENTER, 0, 19);
  lv_obj_add_event_cb(t, cb, LV_EVENT_CLICKED, nullptr);
  return t;
}

void create_menu() {
  overlay = lv_obj_create(scr);
  ui_reset_style(overlay);
  lv_obj_set_size(overlay, SCREEN_W, SCREEN_H);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
  lv_obj_set_clickable(overlay, true);
  lv_obj_set_scrollable(overlay, false);
  lv_obj_add_event_cb(overlay, on_overlay, LV_EVENT_CLICKED, nullptr);
  lv_obj_set_hidden(overlay, true);

  // Taller than it shows, so its bottom corners sit below the screen edge.
  sheet = lv_obj_create(scr);
  ui_reset_style(sheet);
  lv_obj_set_size(sheet, SCREEN_W, SHEET_H + 16);
  lv_obj_set_pos(sheet, 0, SCREEN_H);
  lv_obj_set_style_bg_color(sheet, COL_SURFACE, 0);
  lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(sheet, 14, 0);
  lv_obj_set_clickable(sheet, true);
  lv_obj_set_scrollable(sheet, false);
  lv_obj_add_event_cb(sheet, on_sheet_drag, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(sheet, on_sheet_drag, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(sheet, on_sheet_drag, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(sheet, on_sheet_drag, LV_EVENT_PRESS_LOST, nullptr);
  lv_obj_set_hidden(sheet, true);

  lv_obj_t* handle = lv_obj_create(sheet);
  ui_reset_style(handle);
  lv_obj_set_size(handle, 32, 4);
  lv_obj_set_pos(handle, 144, 7);
  lv_obj_set_style_radius(handle, 2, 0);
  lv_obj_set_style_bg_color(handle, COL_TEXT3, 0);
  lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, 0);

  tile_shuffle = menu_tile(ICON_SHUFFLE, "Shuffle", 12, on_shuffle);
  tile_repeat = menu_tile(ICON_REPEAT, "Repeat", 88, on_repeat);
  tile_devices = menu_tile(ICON_DEVICES, "Devices", 164, on_devices);
  tile_library = menu_tile(ICON_LIBRARY, "Library", 240, on_library);

  sheet_device = ui_label(sheet, &font_text_12, COL_TEXT2, "");
  lv_label_set_long_mode(sheet_device, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(sheet_device, SCREEN_W - 24 - 40, 16);
  lv_obj_set_pos(sheet_device, 12, 206 - SHEET_Y);

  // Settings: a gear in the bottom-right corner, on the device line.
  sheet_settings = ui_icon_button(sheet, ICON_SETTINGS, &font_icons_24, 36, on_settings);
  lv_obj_set_pos(sheet_settings, SCREEN_W - 8 - 36, 214 - 18 - SHEET_Y);
  lv_obj_set_style_text_color(lv_obj_get_child(sheet_settings, 0), COL_TEXT2, 0);
  lv_obj_add_flag(sheet_settings, LV_OBJ_FLAG_EVENT_BUBBLE);  // a drag from it still moves the sheet

  lv_obj_add_event_cb(scr, on_screen_change, LV_EVENT_SCREEN_UNLOADED, nullptr);
  // Also on the way back in: an interrupted screen change never sends UNLOADED.
  lv_obj_add_event_cb(scr, on_screen_change, LV_EVENT_SCREEN_LOAD_START, nullptr);
}

lv_obj_t* row_button(const char* icon, const lv_font_t* font, int size, int cx, lv_event_cb_t cb) {
  lv_obj_t* b = ui_icon_button(scr, icon, font, size, cb);
  lv_obj_set_pos(b, cx - size / 2, 210 - size / 2);
  return b;
}

}  // namespace

lv_obj_t* now_create() {
  scr = lv_obj_create(nullptr);
  lv_obj_set_scrollable(scr, false);
  lv_obj_set_style_bg_color(scr, TINT_IDLE, 0);
  lv_obj_set_style_bg_grad_color(scr, COL_BG, 0);
  lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_main_stop(scr, 0, 0);
  lv_obj_set_style_bg_grad_stop(scr, 210, 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

  // Album art
  art_placeholder = lv_obj_create(scr);
  ui_reset_style(art_placeholder);
  lv_obj_set_size(art_placeholder, ART_SIZE, ART_SIZE);
  lv_obj_set_pos(art_placeholder, 8, 8);
  lv_obj_set_style_radius(art_placeholder, 10, 0);
  lv_obj_set_style_bg_color(art_placeholder, COL_SURFACE2, 0);
  lv_obj_set_style_bg_opa(art_placeholder, LV_OPA_COVER, 0);
  lv_obj_t* note = ui_label(art_placeholder, &font_icons_32, COL_TEXT3, ICON_MUSIC_NOTE);
  lv_obj_center(note);

  art_img = lv_image_create(scr);
  lv_obj_set_size(art_img, ART_SIZE, ART_SIZE);
  lv_obj_set_pos(art_img, 8, 8);
  lv_obj_set_style_radius(art_img, 10, 0);
  lv_obj_set_style_clip_corner(art_img, true, 0);
  lv_obj_set_hidden(art_img, true);

  // Right column: title, suffix, artist, time
  title = ui_label(scr, TITLE_FONTS[0], COL_TEXT, "");
  lv_obj_set_width(title, COL_W);
  lv_obj_set_pos(title, COL_X, COL_TOP);

  suffix = ui_label(scr, &font_text_12, COL_TEXT3, "");
  lv_label_set_long_mode(suffix, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(suffix, COL_W, SUFFIX_H);
  lv_obj_set_x(suffix, COL_X);

  artist = ui_label(scr, &font_text_14, COL_TEXT2, "");
  lv_label_set_long_mode(artist, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(artist, COL_W, ARTIST_H);
  lv_obj_set_x(artist, COL_X);

  t_time = ui_label(scr, &font_text_12, COL_TEXT2, "");
  lv_obj_set_pos(t_time, COL_X, TIME_Y);

  clock_lbl = ui_label(scr, &font_text_12, COL_TEXT2, "");
  lv_obj_align(clock_lbl, LV_ALIGN_TOP_RIGHT, -(SCREEN_W - COL_X - COL_W), 7);
  lv_obj_set_hidden(clock_lbl, true);

  layout_column("Nothing playing", "Pick something from your library");

  // Seek bar: drawn as a thin line; touches come through seek_hit.
  seek = lv_slider_create(scr);
  lv_obj_set_size(seek, 304, 4);
  lv_obj_set_pos(seek, 8, 172);
  lv_slider_set_range(seek, 0, 1000);
  lv_obj_remove_flag(seek, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(seek, lv_color_white(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(seek, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_radius(seek, 2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(seek, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(seek, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(seek, 2, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(seek, lv_color_white(), LV_PART_KNOB);
  lv_obj_set_style_bg_opa(seek, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_bg_opa(seek, LV_OPA_COVER, SEL(LV_PART_KNOB, LV_STATE_PRESSED));
  lv_obj_set_style_pad_all(seek, 2, LV_PART_KNOB);
  lv_obj_set_style_pad_all(seek, 5, SEL(LV_PART_KNOB, LV_STATE_PRESSED));
  lv_obj_set_style_shadow_width(seek, 0, LV_PART_KNOB);
  lv_obj_set_style_outline_width(seek, 0, SEL(LV_PART_MAIN, LV_STATE_FOCUS_KEY));

  // Touch area y 158..182: mostly above the bar, so it stays clear of the
  // bottom row (created after it, so the buttons win where they overlap).
  seek_hit = lv_obj_create(scr);
  ui_reset_style(seek_hit);
  lv_obj_set_size(seek_hit, SCREEN_W, 24);
  lv_obj_set_pos(seek_hit, 0, 158);
  lv_obj_set_clickable(seek_hit, true);
  lv_obj_set_scrollable(seek_hit, false);
  lv_obj_add_event_cb(seek_hit, on_seek, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(seek_hit, on_seek, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(seek_hit, on_seek, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(seek_hit, on_seek, LV_EVENT_PRESS_LOST, nullptr);

  // Bottom row: like | prev play next | menu
  btn_like = row_button(ICON_FAVORITE_BORDER, &font_icons_24, 48, 32, on_like);
  lv_obj_set_style_text_color(lv_obj_get_child(btn_like, 0), COL_TEXT2, 0);
  btn_prev = row_button(ICON_SKIP_PREVIOUS, &font_icons_32, 52, 104, on_prev);
  btn_play = row_button(ICON_PLAY, &font_icons_32, 56, 160, on_play);
  lv_obj_set_style_bg_color(btn_play, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(btn_play, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(btn_play, lv_color_hex(0xD8D8DC), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(btn_play, LV_OPA_COVER, LV_STATE_PRESSED);
  play_icon = lv_obj_get_child(btn_play, 0);
  lv_obj_set_style_text_color(play_icon, lv_color_hex(0x0E0E10), 0);
  btn_next = row_button(ICON_SKIP_NEXT, &font_icons_32, 52, 216, on_next);
  btn_menu = row_button(ICON_MORE_HORIZ, &font_icons_24, 48, 288, on_menu);
  lv_obj_set_style_text_color(lv_obj_get_child(btn_menu, 0), COL_TEXT2, 0);

  create_menu();  // last, so it draws over everything

  for (int i = 0; i < 2; ++i) {
    memset(&art_dsc[i], 0, sizeof(lv_image_dsc_t));
    art_dsc[i].header.magic = LV_IMAGE_HEADER_MAGIC;
    art_dsc[i].header.cf = LV_COLOR_FORMAT_RGB565;
    art_dsc[i].header.w = ART_SIZE;
    art_dsc[i].header.h = ART_SIZE;
    art_dsc[i].header.stride = ART_SIZE * 2;
    art_dsc[i].data_size = ART_SIZE * ART_SIZE * 2;
  }
  return scr;
}

void now_update_playback(const PlaybackState& n) {
  pb = n;
  has_pb = true;

  // Re-fit the column only when the title changes (the font search measures text).
  const char* full = pb.has_item ? pb.title : "Nothing playing";
  if (strcmp(full, shown_title) || !pb.has_item) {
    SCOPY(shown_title, full);
    layout_column(full, pb.has_item ? pb.artist : "Pick something from your library");
  } else {
    lv_label_set_text(artist, pb.artist);
    SCOPY(col_artist, pb.artist);
  }

  set_icon(btn_play, pb.playing ? ICON_PAUSE : ICON_PLAY, lv_color_hex(0x0E0E10));
  lv_obj_set_style_opa(btn_prev, pb.has_item ? LV_OPA_COVER : LV_OPA_40, 0);
  lv_obj_set_style_opa(btn_next, pb.has_item ? LV_OPA_COVER : LV_OPA_40, 0);

  bool can_like = pb.has_item && !pb.is_episode;
  set_icon(btn_like, pb.liked ? ICON_FAVORITE : ICON_FAVORITE_BORDER, pb.liked ? COL_ACCENT : COL_TEXT2);
  lv_obj_set_style_opa(btn_like, can_like ? LV_OPA_COVER : LV_OPA_40, 0);
  update_tiles();

  if (!pb.has_item) {
    lv_label_set_text(t_time, "");
    lv_slider_set_value(seek, 0, LV_ANIM_OFF);
  }
  now_tick();
}

// `pixels` is the shared art buffer (art.h); it is never freed.
void now_update_art(uint16_t* pixels, uint32_t color, bool clear) {
  if (clear || !pixels) {
    lv_obj_set_hidden(art_img, true);
    lv_image_set_src(art_img, nullptr);  // the net task is about to rewrite the pixels
    art_pixels = nullptr;
    set_tint(TINT_IDLE);
  } else {
    art_slot ^= 1;
    art_dsc[art_slot].data = (const uint8_t*)pixels;
    lv_image_set_src(art_img, &art_dsc[art_slot]);
    art_pixels = pixels;
    lv_obj_set_hidden(art_img, false);
    lv_obj_fade_in(art_img, 300, 0);
    set_tint(lv_color_hex(color));
  }
}

// Shows the time, or hides the clock while it's unknown; the column moves when that flips.
void update_clock() {
  char now[8];
  bool known = clock_hhmm(now, sizeof now);
  if (known && strcmp(lv_label_get_text(clock_lbl), now)) lv_label_set_text(clock_lbl, now);
  if (known == !lv_obj_has_flag(clock_lbl, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_set_hidden(clock_lbl, !known);
  layout_column(col_full, col_artist);
}

void now_tick() {
  update_clock();
  if (!has_pb || !pb.has_item || seeking) return;
  uint32_t p = current_progress();
  char a[16], b[16], line[40];
  fmt_time(a, sizeof a, p, false);
  fmt_time(b, sizeof b, pb.duration_ms > p ? pb.duration_ms - p : 0, true);
  snprintf(line, sizeof line, "%s \xC2\xB7 %s", a, b);  // "1:23 · -2:22"
  lv_label_set_text(t_time, line);
  int32_t v = pb.duration_ms ? (int32_t)((uint64_t)p * 1000 / pb.duration_ms) : 0;
  if (lv_slider_get_value(seek) != v) lv_slider_set_value(seek, v, LV_ANIM_OFF);
}

NowWidgets now_widgets() {
  return {art_img, title, suffix, artist, t_time, seek, seek_hit, btn_like, btn_prev, btn_play, btn_next, btn_menu,
          overlay, sheet, tile_shuffle, tile_repeat, tile_devices, tile_library, sheet_device, sheet_settings, clock_lbl};
}

void now_menu_close() {
  lv_anim_delete(sheet, nullptr);
  lv_anim_delete(overlay, nullptr);
  lv_obj_set_style_opa(overlay, LV_OPA_COVER, 0);
  lv_obj_set_y(sheet, SCREEN_H);
  lv_obj_set_hidden(sheet, true);
  lv_obj_set_hidden(overlay, true);
}

bool ui_now_playing() { return has_pb && pb.has_item && pb.playing; }
const uint16_t* ui_now_art() { return art_pixels; }
