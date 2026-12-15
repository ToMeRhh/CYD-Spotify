// Now Playing: album art, track info, transport controls, seek bar and a
// bottom bar with shuffle / repeat / like / devices / library.
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* art_img;
lv_obj_t* art_placeholder;
lv_obj_t* dev_icon;
lv_obj_t* dev_label;
lv_obj_t* title;
lv_obj_t* artist;
lv_obj_t* btn_play;
lv_obj_t* play_icon;
lv_obj_t* btn_prev;
lv_obj_t* btn_next;
lv_obj_t* seek;
lv_obj_t* t_elapsed;
lv_obj_t* t_remaining;
lv_obj_t* btn_shuffle;
lv_obj_t* btn_repeat;
lv_obj_t* btn_like;
lv_obj_t* btn_devices;

lv_image_dsc_t art_dsc[2];
int art_slot = 0;
uint16_t* art_pixels = nullptr;  // owned; shown by art_img

PlaybackState pb;
bool seeking = false;
bool has_pb = false;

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

// --- events ------------------------------------------------------------------

void on_play(lv_event_t*) {
  // Optimistic feedback; the network task confirms or corrects it.
  pb.playing = !pb.playing;
  set_icon(btn_play, pb.playing ? ICON_PAUSE : ICON_PLAY, lv_color_hex(0x0E0E10));
  net_send(Cmd::PlayPause, pb.playing ? 1 : 0);  // the state the user now sees
}
void on_prev(lv_event_t*) { net_send(Cmd::Previous); }
void on_next(lv_event_t*) { net_send(Cmd::Next); }
void on_shuffle(lv_event_t*) { net_send(Cmd::ToggleShuffle); }
void on_repeat(lv_event_t*) { net_send(Cmd::CycleRepeat); }
void on_like(lv_event_t*) {
  if (!pb.has_item || pb.is_episode) return;
  set_icon(btn_like, pb.liked ? ICON_FAVORITE_BORDER : ICON_FAVORITE, pb.liked ? COL_TEXT2 : COL_ACCENT);
  pb.liked = !pb.liked;
  net_send(Cmd::ToggleLike);
}
void on_devices(lv_event_t*) { ui_go(Screen::Devices); }
void on_library(lv_event_t*) { ui_go(Screen::Library); }

void on_seek(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  bool release = code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST;
  if (!pb.has_item || !pb.duration_ms) {
    if (release) seeking = false;  // the track may have ended mid-drag
    return;
  }
  int32_t v = lv_slider_get_value(seek);
  uint32_t ms = (uint64_t)pb.duration_ms * v / 1000;
  if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
    seeking = true;
    char buf[16];
    fmt_time(buf, sizeof buf, ms, false);
    lv_label_set_text(t_elapsed, buf);
  } else if (release) {
    seeking = false;
    pb.progress_ms = ms;
    pb.stamp_ms = lv_tick_get();
    net_send(Cmd::Seek, (int32_t)ms);
  }
}

lv_obj_t* bar_button(const char* icon, int cx, lv_event_cb_t cb) {
  lv_obj_t* b = ui_icon_button(scr, icon, &font_icons_24, 40, cb);
  lv_obj_set_pos(b, cx - 20, 198);
  lv_obj_set_style_text_color(lv_obj_get_child(b, 0), COL_TEXT2, 0);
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
  lv_obj_set_pos(art_placeholder, 12, 14);
  lv_obj_set_style_radius(art_placeholder, 12, 0);
  lv_obj_set_style_bg_color(art_placeholder, COL_SURFACE2, 0);
  lv_obj_set_style_bg_opa(art_placeholder, LV_OPA_COVER, 0);
  lv_obj_t* note = ui_label(art_placeholder, &font_icons_32, COL_TEXT3, ICON_MUSIC_NOTE);
  lv_obj_center(note);

  art_img = lv_image_create(scr);
  lv_obj_set_size(art_img, ART_SIZE, ART_SIZE);
  lv_obj_set_pos(art_img, 12, 14);
  lv_obj_set_style_radius(art_img, 12, 0);
  lv_obj_set_style_clip_corner(art_img, true, 0);
  lv_obj_set_hidden(art_img, true);

  // Right column: device, title, artist, transport
  const int col_x = 176, col_w = 134;
  dev_icon = ui_label(scr, &font_icons_18, COL_ACCENT, ICON_SPEAKER);
  lv_obj_set_pos(dev_icon, col_x, 13);
  dev_label = ui_label(scr, &font_text_12, COL_TEXT2, "");
  lv_label_set_long_mode(dev_label, LV_LABEL_LONG_DOT);
  lv_obj_set_size(dev_label, col_w - 22, 16);
  lv_obj_set_pos(dev_label, col_x + 22, 14);

  title = ui_label(scr, &font_text_20b, COL_TEXT, "Nothing playing");
  lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
  lv_obj_set_width(title, col_w);
  lv_obj_set_style_max_height(title, 50, 0);
  lv_obj_set_style_text_line_space(title, -1, 0);
  lv_obj_set_pos(title, col_x, 36);

  artist = ui_label(scr, &font_text_14, COL_TEXT2, "Pick something from your library");
  lv_label_set_long_mode(artist, LV_LABEL_LONG_DOT);
  lv_obj_set_size(artist, col_w, 19);  // one line; the title may take two

  const int cx = col_x + col_w / 2, cy = 140;
  btn_prev = ui_icon_button(scr, ICON_SKIP_PREVIOUS, &font_icons_32, 44, on_prev);
  lv_obj_set_pos(btn_prev, cx - 50 - 22, cy - 22);
  btn_next = ui_icon_button(scr, ICON_SKIP_NEXT, &font_icons_32, 44, on_next);
  lv_obj_set_pos(btn_next, cx + 50 - 22, cy - 22);

  btn_play = ui_icon_button(scr, ICON_PLAY, &font_icons_32, 52, on_play);
  lv_obj_set_pos(btn_play, cx - 26, cy - 26);
  lv_obj_set_style_bg_color(btn_play, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(btn_play, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(btn_play, lv_color_hex(0xD8D8DC), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(btn_play, LV_OPA_COVER, LV_STATE_PRESSED);
  play_icon = lv_obj_get_child(btn_play, 0);
  lv_obj_set_style_text_color(play_icon, lv_color_hex(0x0E0E10), 0);

  // Seek bar
  seek = lv_slider_create(scr);
  lv_obj_set_size(seek, 296, 4);
  lv_obj_set_pos(seek, 12, 174);
  lv_slider_set_range(seek, 0, 1000);
  lv_obj_set_ext_click_area(seek, 14);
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
  lv_obj_add_event_cb(seek, on_seek, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(seek, on_seek, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(seek, on_seek, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(seek, on_seek, LV_EVENT_PRESS_LOST, nullptr);

  t_elapsed = ui_label(scr, &font_text_12, COL_TEXT2, "0:00");
  lv_obj_set_pos(t_elapsed, 12, 182);
  t_remaining = ui_label(scr, &font_text_12, COL_TEXT2, "");
  lv_obj_align(t_remaining, LV_ALIGN_TOP_RIGHT, -12, 182);

  // Bottom bar
  btn_shuffle = bar_button(ICON_SHUFFLE, 36, on_shuffle);
  btn_repeat = bar_button(ICON_REPEAT, 98, on_repeat);
  btn_like = bar_button(ICON_FAVORITE_BORDER, 160, on_like);
  btn_devices = bar_button(ICON_DEVICES, 222, on_devices);
  bar_button(ICON_LIBRARY, 284, on_library);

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

  // Device line
  if (pb.has_device) {
    lv_label_set_text(dev_label, pb.device.name);
    lv_obj_set_hidden(dev_icon, false);
  } else {
    lv_label_set_text(dev_label, "No active device");
    lv_obj_set_hidden(dev_icon, true);
  }
  lv_obj_set_x(dev_label, pb.has_device ? 176 + 22 : 176);

  // Title & artist
  if (pb.has_item) {
    lv_label_set_text(title, pb.title);
    lv_label_set_text(artist, pb.artist);
  } else {
    lv_label_set_text(title, "Nothing playing");
    lv_label_set_text(artist, "Pick something from your library");
  }
  lv_obj_update_layout(title);
  lv_obj_set_pos(artist, 176, 36 + lv_obj_get_height(title) + 4);

  set_icon(btn_play, pb.playing ? ICON_PAUSE : ICON_PLAY, lv_color_hex(0x0E0E10));
  lv_obj_set_style_opa(btn_prev, pb.has_item ? LV_OPA_COVER : LV_OPA_40, 0);
  lv_obj_set_style_opa(btn_next, pb.has_item ? LV_OPA_COVER : LV_OPA_40, 0);

  set_icon(btn_shuffle, ICON_SHUFFLE, pb.shuffle ? COL_ACCENT : COL_TEXT2);
  set_icon(btn_repeat, pb.repeat == RepeatMode::Track ? ICON_REPEAT_ONE : ICON_REPEAT,
           pb.repeat == RepeatMode::Off ? COL_TEXT2 : COL_ACCENT);
  bool can_like = pb.has_item && !pb.is_episode;
  set_icon(btn_like, pb.liked ? ICON_FAVORITE : ICON_FAVORITE_BORDER, pb.liked ? COL_ACCENT : COL_TEXT2);
  lv_obj_set_style_opa(btn_like, can_like ? LV_OPA_COVER : LV_OPA_40, 0);
  set_icon(btn_devices, ICON_DEVICES, pb.has_device ? COL_ACCENT : COL_TEXT2);

  if (!pb.has_item) {
    lv_label_set_text(t_elapsed, "");
    lv_label_set_text(t_remaining, "");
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

void now_tick() {
  if (!has_pb || !pb.has_item || seeking) return;
  uint32_t p = current_progress();
  char a[16], b[16];
  fmt_time(a, sizeof a, p, false);
  fmt_time(b, sizeof b, pb.duration_ms > p ? pb.duration_ms - p : 0, true);
  lv_label_set_text(t_elapsed, a);
  lv_label_set_text(t_remaining, b);
  lv_obj_align(t_remaining, LV_ALIGN_TOP_RIGHT, -12, 182);
  int32_t v = pb.duration_ms ? (int32_t)((uint64_t)p * 1000 / pb.duration_ms) : 0;
  if (lv_slider_get_value(seek) != v) lv_slider_set_value(seek, v, LV_ANIM_OFF);
}

bool ui_now_playing() { return has_pb && pb.has_item && pb.playing; }
const uint16_t* ui_now_art() { return art_pixels; }
