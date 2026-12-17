#include "portal.h"

#include "mem_report.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include <algorithm>
#include <vector>

#include "config.h"
#include "model.h"
#include "net.h"
#include "settings.h"
#include "spotify.h"

namespace {

WebServer server(80);
DNSServer dns;
bool ap = false;
bool started = false;
bool serving = false;  // the HTTP server is listening
std::vector<String> networks;

const char CSS[] PROGMEM = R"css(
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0;font:15px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",Inter,Roboto,sans-serif;background:#0e0e10;color:#eee;padding:24px 16px}
main{max-width:520px;margin:0 auto}
h1{font-size:22px;margin:0 0 4px;display:flex;align-items:center;gap:10px}
h1 i{width:12px;height:12px;border-radius:50%;background:#1ed760;display:inline-block}
.sub{color:#9a9aa2;margin:0 0 20px}
.card{background:#18181b;border:1px solid #26262b;border-radius:16px;padding:18px;margin:0 0 14px}
.card h2{font-size:15px;margin:0 0 10px;display:flex;gap:10px;align-items:center}
.n{display:inline-grid;place-items:center;width:22px;height:22px;border-radius:50%;background:#26262b;font-size:12px;color:#bbb}
label{display:block;font-size:13px;color:#a1a1aa;margin:10px 0 4px}
input,select{width:100%;padding:11px 12px;border-radius:10px;border:1px solid #2e2e34;background:#0e0e10;color:#fff;font-size:15px}
input:focus{outline:none;border-color:#1ed760}
.btn{display:inline-block;width:100%;text-align:center;margin-top:14px;padding:12px;border:0;border-radius:999px;background:#1ed760;color:#000;font-weight:600;font-size:15px;text-decoration:none;cursor:pointer}
.btn.ghost{background:#26262b;color:#eee}.btn.danger{background:#3a1d1d;color:#ffb4b4}
code{background:#0e0e10;border:1px solid #2e2e34;border-radius:6px;padding:2px 6px;font-size:13px;word-break:break-all}
small,.muted{color:#8b8b93;font-size:13px}
ol{padding-left:18px;margin:6px 0}li{margin:4px 0}
.ok{color:#1ed760}.err{color:#ff8a8a}
.row{display:flex;gap:8px}.row form{flex:1}
details summary{cursor:pointer;color:#a1a1aa;font-size:13px;margin-top:10px}
a{color:#1ed760}
)css";

String esc(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";  // values also go in single-quoted attributes
    else o += c;
  }
  return o;
}

String page_head() {
  String h;
  h.reserve(2600);
  h += F("<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
         "<title>CYD Spotify</title><style>");
  h += FPSTR(CSS);
  h += F("</style></head><body><main><h1><i></i>CYD Spotify</h1>");
  return h;
}

// Footer with the memory numbers: handy when reporting a problem.
String page_foot() {
  return "<p class=muted style='text-align:center;margin-top:18px;font-size:11px'>" + mem_summary() +
         " &middot; stack " + String(net_stack_min_free() / 1024.0f, 1) + " KB</p></main></body></html>";
}

String page(const String& body) {
  String h = page_head();
  h.reserve(h.length() + body.length() + 32);
  h += body;
  h += page_foot();
  return h;
}

void send_page(const String& body, int code = 200) { server.send(code, "text/html; charset=utf-8", page(body)); }

String redirect_uri_help() {
  return "<code>" + esc(g_settings.redirect_uri) + "</code>";
}

String app_fields() {
  String b;
  b += F("<label>Spotify Client ID</label><input name=client_id required autocomplete=off spellcheck=false value='");
  b += esc(g_settings.client_id);
  b += F("' placeholder='32 hex characters'>");
  b += F("<details><summary>Advanced: redirect URI</summary><label>Redirect URI</label><input name=redirect value='");
  b += esc(g_settings.redirect_uri);
  b += F("'><small>Keep the default unless you host <code>docs/callback.html</code> on your own HTTPS site "
         "(then you won't need to copy & paste after logging in).</small></details>");
  return b;
}

String app_help() {
  String b;
  b += F("<ol><li>Open <a href='https://developer.spotify.com/dashboard' target=_blank>developer.spotify.com/dashboard</a> and <b>Create app</b>.</li>"
         "<li>Add this <b>Redirect URI</b>: ");
  b += redirect_uri_help();
  b += F("</li><li>Tick <b>Web API</b>, save, and copy the <b>Client ID</b> here. No client secret needed.</li></ol>");
  return b;
}

// --- AP (first-time) setup -------------------------------------------------

void scan_networks() {
  networks.clear();
  int n = WiFi.scanNetworks(false, false);
  if (n < 0) {
    // The STA half is busy retrying the saved network; stop that and try again.
    WiFi.disconnect(false);
    delay(100);
    n = WiFi.scanNetworks(false, false);
  }
  // Strongest first (the driver usually sorts already, but not always).
  std::vector<std::pair<int, String>> found;
  for (int i = 0; i < n; ++i) {
    String s = WiFi.SSID(i);
    if (s.isEmpty()) continue;
    auto it = std::find_if(found.begin(), found.end(), [&](const std::pair<int, String>& f) { return f.second == s; });
    if (it == found.end()) found.emplace_back(WiFi.RSSI(i), s);
    else it->first = std::max(it->first, (int)WiFi.RSSI(i));
  }
  WiFi.scanDelete();
  std::sort(found.begin(), found.end(), [](const std::pair<int, String>& a, const std::pair<int, String>& b) {
    return a.first > b.first;
  });
  for (auto& f : found) networks.push_back(f.second);
}

// A real <select> of the scanned networks plus "Other…" for a hidden one.
// (An <input list=…> datalist doesn't open in the phone's captive-portal
// browser, and Chrome filters it by the prefilled name.) The select is named
// `pick`; the text box `ssid` wins when filled.
String network_picker() {
  const String& saved = g_settings.wifi_ssid;
  bool saved_listed = std::find(networks.begin(), networks.end(), saved) != networks.end();
  bool other = networks.empty() || (saved.length() && !saved_listed);
  String b;
  b += F("<label>Network</label>");
  if (!networks.empty()) {
    b += F("<select name=pick id=pick onchange=pickNet()>");
    for (auto& n : networks) {
      b += "<option value='" + esc(n) + "'";
      if (n == saved) b += F(" selected");
      b += ">" + esc(n) + "</option>";
    }
    b += F("<option value=''");
    if (other) b += F(" selected");
    b += F(">Other network&hellip;</option></select>");
  }
  b += F("<input name=ssid id=ssid autocomplete=off spellcheck=false placeholder='Network name'");
  if (other) b += " value='" + esc(saved) + "'";
  if (!networks.empty()) {
    b += F(" style='margin-top:8px'");
    if (!other) b += F(" hidden");
  }
  b += F("><small>");
  if (networks.empty()) b += F("No networks found &middot; ");
  b += F("<a href='/?rescan=1'>Rescan</a> &middot; 2.4 GHz networks only</small>"
         "<script>function pickNet(){var p=document.getElementById('pick'),s=document.getElementById('ssid');"
         "s.hidden=p.value!=='';s.value='';if(!s.hidden)s.focus()}</script>");
  return b;
}

void handle_ap_root() {
  if (server.hasArg("rescan")) scan_networks();
  String b;
  b += F("<p class=sub>Let's get your display online.</p>");
  if (g_model.status_msg[0]) {
    b += "<p class=err>";
    b += esc(g_model.status_msg);
    b += "</p>";
  }
  b += F("<form method=post action=/save><div class=card><h2><span class=n>1</span>Wi-Fi</h2>");
  b += network_picker();
  b += F("<label>Password</label><input name=pass type=password autocomplete=off></div>"
         "<div class=card><h2><span class=n>2</span>Spotify app</h2>");
  b += app_help();
  b += app_fields();
  b += F("</div><button class=btn>Save &amp; connect</button></form>");
  send_page(b);
}

void handle_save() {
  String ssid = server.arg("ssid");
  ssid.trim();
  if (ssid.isEmpty()) ssid = server.arg("pick");  // chosen from the list
  if (ssid.isEmpty()) {
    send_page("<p class=err>Please choose a Wi-Fi network.</p><a class='btn ghost' href=/>Back</a>", 400);
    return;
  }
  settings_save_wifi(ssid, server.arg("pass"));
  String cid = server.arg("client_id");
  cid.trim();
  String redirect = server.arg("redirect");
  redirect.trim();
  if (cid.length()) settings_save_spotify_app(cid, redirect);
  send_page(F("<div class=card><h2>Saved</h2><p>The display is restarting and joining your Wi-Fi. "
              "Reconnect this phone to your usual network, then follow the instructions on the screen.</p></div>"));
  net_restart_soon();
}

// --- Normal (station) mode ----------------------------------------------------

void handle_sta_root() {
  String b;
  bool linked = g_model.phase == AppPhase::Ready;
  if (linked) {
    b += F("<p class=sub>Connected and ready.</p><div class=card><h2>Spotify</h2><p>Linked as <b>");
    b += esc(g_model.user_name[0] ? g_model.user_name : "your account");
    b += F("</b>.</p><form method=post action=/unlink><button class='btn ghost'>Unlink account</button></form></div>");
  } else {
    b += F("<p class=sub>Almost there \xE2\x80\x94 link your Spotify account.</p>");
    if (g_model.status_msg[0]) b += "<p class=err>" + esc(g_model.status_msg) + "</p>";
    bool have_app = g_settings.client_id.length() > 0;
    b += F("<div class=card><h2><span class=n>1</span>Spotify app</h2>");
    if (have_app) {
      b += F("<p class=muted>Client ID <code>");
      b += esc(g_settings.client_id.substring(0, 6)) + "&hellip;</code> &middot; redirect URI " + redirect_uri_help();
      b += F("</p><details><summary>Change</summary><form method=post action=/app>");
      b += app_help() + app_fields();
      b += F("<button class='btn ghost'>Save</button></form></details></div>");
    } else {
      b += app_help();
      b += F("<form method=post action=/app>");
      b += app_fields();
      b += F("<button class=btn>Save</button></form></div>");
    }
    if (have_app) {
      bool loopback = g_settings.redirect_uri.startsWith("http://127.0.0.1") ||
                      g_settings.redirect_uri.startsWith("http://[::1]");
      b += F("<div class=card><h2><span class=n>2</span>Log in to Spotify</h2>"
             "<a class=btn href=/login target=_blank rel=noopener>Log in with Spotify</a>");
      if (loopback) {
        b += F("<p class=muted>A new tab opens. After you approve, it lands on a page that <b>fails to load</b> "
               "(<code>127.0.0.1</code>) \xE2\x80\x94 that's expected.</p></div>"
               "<div class=card><h2><span class=n>3</span>Paste the address</h2>"
               "<p class=muted>Copy the full address from that tab's address bar and paste it here.</p>"
               "<form method=post action=/code><input name=url required autocomplete=off spellcheck=false "
               "placeholder='http://127.0.0.1:8888/callback?code=...'><button class=btn>Finish</button></form></div>");
      } else {
        b += F("<p class=muted>You'll be sent back here automatically.</p></div>");
      }
    }
  }
  b += F("<a class='card' href=/display style='display:block;text-decoration:none;color:inherit'>"
         "<h2>Screen &amp; photos &rarr;</h2><p class=muted style='margin:0'>Photo screensaver, quiet hours, time zone</p></a>");
  b += F("<details class=card><summary>Device</summary><p class=muted>Wi-Fi <b>");
  b += esc(g_settings.wifi_ssid);
  b += F("</b> &middot; IP ");
  b += WiFi.localIP().toString();
  b += F(" &middot; <a href='http://" DEVICE_HOSTNAME ".local/'>" DEVICE_HOSTNAME ".local</a></p>"
         "<div class=row><form method=post action=/calibrate><button class='btn ghost'>Recalibrate touch</button></form>"
         "<form method=post action=/restart><button class='btn ghost'>Restart</button></form></div>"
         "<div class=row><form method=post action=/forget-wifi><button class='btn danger'>Change Wi-Fi</button></form>"
         "<form method=post action=/factory onsubmit=\"return confirm('Erase all settings?')\"><button class='btn danger'>Factory reset</button></form></div></details>");
  send_page(b);
}

void handle_app() {
  String cid = server.arg("client_id");
  cid.trim();
  String redirect = server.arg("redirect");
  redirect.trim();
  if (cid.length()) settings_save_spotify_app(cid, redirect);
  server.sendHeader("Location", "/");
  server.send(303);
}

void handle_login() {
  if (g_settings.client_id.isEmpty()) {
    server.sendHeader("Location", "/");
    server.send(303);
    return;
  }
  // The state carries our address so the optional HTTPS bounce page can send the browser back.
  String url = spotify::auth_url(WiFi.localIP().toString());
  server.sendHeader("Location", url);
  server.send(302);
}

void finish_link(const String& input) {
  String err;
  if (spotify::exchange_code(input, err)) {
    send_page(F("<div class=card><h2 class=ok>You're all set</h2><p>Your display is now linked to Spotify. "
                "You can close this page.</p></div>"));
    net_on_linked();
  } else {
    send_page("<div class=card><h2 class=err>Linking failed</h2><p>" + esc(err) +
                  "</p><a class='btn ghost' href=/>Try again</a></div>",
              400);
  }
}

void handle_code() { finish_link(server.arg("url")); }

void handle_callback() {
  if (server.hasArg("error")) {
    finish_link("?error=" + server.arg("error"));
    return;
  }
  finish_link(server.arg("code"));
}

void handle_unlink() {
  spotify::unlink();
  model_set_status(AppPhase::NeedLink);
  server.sendHeader("Location", "/");
  server.send(303);
}

void handle_calibrate() {
  settings_clear_touch_cal();
  send_page(F("<div class=card><h2>Restarting</h2><p>Follow the arrows on the display.</p></div>"));
  net_restart_soon();
}

void handle_restart() {
  send_page(F("<div class=card><h2>Restarting&hellip;</h2></div>"));
  net_restart_soon();
}

void handle_forget_wifi() {
  settings_save_wifi("", "");
  send_page(F("<div class=card><h2>Wi-Fi cleared</h2><p>Join the <b>" SETUP_AP_SSID
              "</b> network to set up a new one.</p></div>"));
  net_restart_soon();
}

void handle_factory() {
  settings_factory_reset();
  settings_clear_touch_cal();
  send_page(F("<div class=card><h2>Erased</h2><p>Restarting into setup mode.</p></div>"));
  net_restart_soon();
}

void handle_not_found() {
  if (ap) {
    // Captive portal: send every unknown URL to the setup page.
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    server.send(302);
    return;
  }
  server.send(404, "text/plain", "Not found");
}

}  // namespace

String portal_page(const String& body) { return page(body); }
String portal_page_head() { return page_head(); }
String portal_page_foot() { return page_foot(); }
String portal_esc(const String& s) { return esc(s); }

void portal_begin(bool ap_mode) {
  if (started) return;
  started = true;
  ap = ap_mode;
  if (ap) {
    WiFi.mode(WIFI_AP_STA);
    scan_networks();
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", WiFi.softAPIP());
    server.on("/", HTTP_GET, handle_ap_root);
    server.on("/save", HTTP_POST, handle_save);
  } else {
    server.on("/", HTTP_GET, handle_sta_root);
    server.on("/app", HTTP_POST, handle_app);
    server.on("/login", HTTP_GET, handle_login);
    server.on("/code", HTTP_POST, handle_code);
    server.on("/callback", HTTP_GET, handle_callback);
    server.on("/unlink", HTTP_POST, handle_unlink);
    server.on("/calibrate", HTTP_POST, handle_calibrate);
    server.on("/restart", HTTP_POST, handle_restart);
    server.on("/forget-wifi", HTTP_POST, handle_forget_wifi);
    server.on("/factory", HTTP_POST, handle_factory);
    portal_display_routes(server);
  }
  server.onNotFound(handle_not_found);
}

void portal_loop() {
  if (!started) return;
  // The page can be switched off on the device, but never while it is needed
  // to finish setup (Wi-Fi, Spotify app, linking).
  bool want = ap || g_settings.web_enabled || g_model.phase != AppPhase::Ready;
  if (want != serving) {
    serving = want;
    if (want) server.begin();
    else server.stop();
    Serial.printf("[web] page %s\n", want ? "on" : "off");
  }
  if (!serving) return;
  if (ap) dns.processNextRequest();
  uint32_t t0 = millis();
  server.handleClient();
  // The page shares the net task with Spotify calls, so a slow one shows here.
  uint32_t ms = millis() - t0;
  if (ms > 300) Serial.printf("[web] %s took %u ms\n", server.uri().c_str(), (unsigned)ms);
}
