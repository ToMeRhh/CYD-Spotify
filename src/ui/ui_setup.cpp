// Setup / status screen: boot, Wi-Fi provisioning and Spotify linking.
#include "ui_internal.h"

namespace {

lv_obj_t* scr;
lv_obj_t* qr_card;
lv_obj_t* qr;
lv_obj_t* spinner;
lv_obj_t* title;
lv_obj_t* body;
lv_obj_t* note;
lv_obj_t* brand;

void layout_with_qr(bool with_qr) {
  if (with_qr) {
    lv_obj_set_hidden(qr_card, false);
    lv_obj_set_hidden(spinner, true);
    for (lv_obj_t* o : {title, body, note}) {
      lv_obj_set_width(o, 150);
      lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_LEFT, 0);
    }
    // lv_obj_align, not lv_obj_set_pos: set_pos keeps the CENTER alignment from
    // the other layout and would offset the title from the middle of the screen.
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 156, 52);
    lv_obj_align_to(body, title, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 6);
    lv_obj_align_to(note, body, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 8);
  } else {
    lv_obj_set_hidden(qr_card, true);
    lv_obj_set_hidden(spinner, false);
    for (lv_obj_t* o : {title, body, note}) {
      lv_obj_set_width(o, 280);
      lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_align(spinner, LV_ALIGN_CENTER, 0, -36);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, 10);
    lv_obj_align_to(body, title, LV_ALIGN_OUT_BOTTOM_MID, 0, 4);
    lv_obj_align_to(note, body, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
  }
}

}  // namespace

lv_obj_t* setup_create() {
  scr = lv_obj_create(nullptr);
  lv_obj_set_scrollable(scr, false);
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x16241B), 0);
  lv_obj_set_style_bg_grad_color(scr, COL_BG, 0);
  lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

  brand = ui_label(scr, &font_text_12, COL_TEXT3, "CYD \xC2\xB7 SPOTIFY");
  lv_obj_set_style_text_letter_space(brand, 2, 0);
  lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, 12);

  qr_card = lv_obj_create(scr);
  ui_reset_style(qr_card);
  lv_obj_set_size(qr_card, 132, 132);
  lv_obj_set_pos(qr_card, 12, 56);
  lv_obj_set_style_bg_color(qr_card, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(qr_card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(qr_card, 12, 0);
  qr = lv_qrcode_create(qr_card);
  lv_qrcode_set_size(qr, 116);
  lv_qrcode_set_dark_color(qr, lv_color_hex(0x0E0E10));
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_obj_center(qr);

  spinner = lv_spinner_create(scr);
  lv_obj_set_size(spinner, 40, 40);
  lv_obj_set_style_arc_width(spinner, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, 4, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, COL_SURFACE2, LV_PART_MAIN);
  lv_obj_set_style_arc_color(spinner, COL_ACCENT, LV_PART_INDICATOR);

  title = ui_label(scr, &font_text_20b, COL_TEXT, "Starting\xE2\x80\xA6");
  lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
  body = ui_label(scr, &font_text_14, COL_TEXT2, "");
  lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
  note = ui_label(scr, &font_text_12, COL_ERROR, "");
  lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);

  layout_with_qr(false);
  return scr;
}

void setup_update() {
  struct {
    AppPhase phase;
    char ip[16], ssid[33], status_msg[96];
  } m;
  {
    ModelGuard g;
    m.phase = g_model.phase;
    SCOPY(m.ip, g_model.ip);
    SCOPY(m.ssid, g_model.ssid);
    SCOPY(m.status_msg, g_model.status_msg);
  }
  char buf[160];
  switch (m.phase) {
    case AppPhase::Boot:
      lv_label_set_text(title, "Starting\xE2\x80\xA6");
      lv_label_set_text(body, "");
      lv_label_set_text(note, "");
      layout_with_qr(false);
      break;

    case AppPhase::Connecting:
      lv_label_set_text(title, m.status_msg[0] ? "Connecting" : "Joining Wi-Fi");
      snprintf(buf, sizeof buf, "%s", m.status_msg[0] ? m.status_msg : m.ssid);
      lv_label_set_text(body, buf);
      lv_label_set_text(note, "");
      layout_with_qr(false);
      break;

    case AppPhase::WifiSetup: {
      lv_qrcode_update(qr, "WIFI:T:nopass;S:" SETUP_AP_SSID ";;", strlen("WIFI:T:nopass;S:" SETUP_AP_SSID ";;"));
      lv_label_set_text(title, "Let's set up");
      snprintf(buf, sizeof buf, "1. Scan to join the\n\"%s\" Wi-Fi\n2. Open %s if the setup page doesn't pop up",
               SETUP_AP_SSID, m.ip);
      lv_label_set_text(body, buf);
      lv_label_set_text(note, m.status_msg);
      layout_with_qr(true);
      break;
    }

    case AppPhase::NeedLink: {
      char url[48];
      snprintf(url, sizeof url, "http://%s/", m.ip);
      lv_qrcode_update(qr, url, strlen(url));
      lv_label_set_text(title, "Link Spotify");
      snprintf(buf, sizeof buf, "Scan with a phone on the same Wi-Fi, or open\n%s", m.ip);
      lv_label_set_text(body, buf);
      lv_label_set_text(note, m.status_msg);
      layout_with_qr(true);
      break;
    }

    case AppPhase::Ready:
      break;
  }
}
