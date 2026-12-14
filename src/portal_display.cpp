// Web page for the photo screensaver, quiet hours and time zone, plus the
// photo upload / list / delete endpoints. Runs in the network task.
#include <WebServer.h>

#include "clock.h"
#include "config.h"
#include "photos.h"
#include "portal.h"
#include "settings.h"

#define TOSTR_(x) #x
#define TOSTR(x) TOSTR_(x)

namespace {

WebServer* srv = nullptr;

// Upload state (one upload at a time; WebServer is single-threaded).
fs::File up_file;
String up_name;   // file being written (removed again on failure)
String up_done;   // last completed upload, for the response
String up_error;
size_t up_size = 0;

String fmt_bytes(uint64_t b) {
  char buf[24];
  if (b >= 1024ULL * 1024 * 1024) snprintf(buf, sizeof buf, "%.1f GB", b / 1073741824.0);
  else if (b >= 1024 * 1024) snprintf(buf, sizeof buf, "%.1f MB", b / 1048576.0);
  else snprintf(buf, sizeof buf, "%u KB", (unsigned)(b / 1024));
  return buf;
}

String hhmm(uint16_t m) {
  char buf[8];
  snprintf(buf, sizeof buf, "%02u:%02u", m / 60, m % 60);
  return buf;
}

uint16_t parse_hhmm(const String& s, uint16_t fallback) {
  int colon = s.indexOf(':');
  if (colon < 1) return fallback;
  int h = s.substring(0, colon).toInt(), m = s.substring(colon + 1).toInt();
  if (h < 0 || h > 23 || m < 0 || m > 59) return fallback;
  return h * 60 + m;
}

String option(int value, const char* label, int current) {
  String o = "<option value=" + String(value);
  if (value == current) o += " selected";
  o += ">";
  o += label;
  o += "</option>";
  return o;
}

// Page-specific CSS and JS. The JS crops/zooms each picked photo to exactly
// 320x240 on a canvas and uploads it as a baseline JPEG the device can decode.
const char DISPLAY_EXTRA[] PROGMEM = R"html(
<style>
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(96px,1fr));gap:8px;margin-top:10px}
.ph{position:relative;aspect-ratio:4/3;border-radius:10px;overflow:hidden;background:#0e0e10}
.ph img{width:100%;height:100%;object-fit:cover;display:block}
.ph button{position:absolute;top:4px;right:4px;width:26px;height:26px;border-radius:50%;border:0;background:#000a;color:#fff;font-size:15px;cursor:pointer}
#ed{margin-top:12px}#ed canvas{width:100%;aspect-ratio:4/3;border-radius:10px;touch-action:none;cursor:grab;background:#000;display:block}
.chk{display:flex;align-items:center;gap:10px;margin:8px 0}.chk input{width:auto}
.two{display:grid;grid-template-columns:1fr 1fr;gap:10px}
input[type=range]{padding:0;accent-color:#1ed760}
</style>
<script>
const W=320,H=240;let q=[],img,sc=1,ms=1,ox=0,oy=0,total=0,cv,cx;
function $(i){return document.getElementById(i)}
async function load(f){try{return await createImageBitmap(f,{imageOrientation:'from-image'})}catch(e){
 return await new Promise((ok,no)=>{const i=new Image();i.onload=()=>ok(i);i.onerror=no;i.src=URL.createObjectURL(f)})}}
function clamp(){ox=Math.min(0,Math.max(W-img.width*sc,ox));oy=Math.min(0,Math.max(H-img.height*sc,oy))}
function draw(){clamp();cx.fillStyle='#000';cx.fillRect(0,0,W,H);cx.imageSmoothingQuality='high';cx.drawImage(img,ox,oy,img.width*sc,img.height*sc)}
async function next(){if(!q.length){$('ed').hidden=true;location.reload();return}
 const f=q.shift();try{img=await load(f)}catch(e){alert('Can\'t read '+f.name);return next()}
 ms=Math.max(W/img.width,H/img.height);sc=ms;$('zoom').value=1;ox=(W-img.width*sc)/2;oy=(H-img.height*sc)/2;
 $('cnt').textContent=(total-q.length)+' of '+total;$('ed').hidden=false;draw()}
function pick(e){q=[...e.target.files];total=q.length;e.target.value='';if(q.length)next()}
function zoom(v){const ns=ms*v;ox=W/2-(W/2-ox)*ns/sc;oy=H/2-(H/2-oy)*ns/sc;sc=ns;draw()}
function up(){const b=$('upb');b.disabled=true;b.textContent='Uploading…';cv.toBlob(bl=>{const fd=new FormData();fd.append('photo',bl,'photo.jpg');
 fetch('/photos',{method:'POST',body:fd}).then(r=>r.ok?next():r.text().then(t=>alert(t))).catch(()=>alert('Upload failed'))
 .finally(()=>{b.disabled=false;b.textContent='Upload'})},'image/jpeg',0.88)}
function del(n,el){if(!confirm('Delete this photo?'))return;fetch('/photos/delete?n='+encodeURIComponent(n),{method:'POST'}).then(r=>{if(r.ok)el.closest('.ph').remove();else alert('Couldn\'t delete it (it may be on screen right now). Try again in a moment.')})}
const TZ=[['UTC','UTC0'],['Europe/London','GMT0BST,M3.5.0/1,M10.5.0'],['Europe/Dublin','GMT0IST,M3.5.0/1,M10.5.0'],['Europe/Lisbon','WET0WEST,M3.5.0/1,M10.5.0'],
['Europe/Paris','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Berlin','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Madrid','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Rome','CET-1CEST,M3.5.0,M10.5.0/3'],
['Europe/Amsterdam','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Stockholm','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Warsaw','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Zurich','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Brussels','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Vienna','CET-1CEST,M3.5.0,M10.5.0/3'],
['Europe/Prague','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Oslo','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Copenhagen','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Budapest','CET-1CEST,M3.5.0,M10.5.0/3'],
['Europe/Athens','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Europe/Helsinki','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Europe/Kyiv','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Europe/Bucharest','EET-2EEST,M3.5.0/3,M10.5.0/4'],
['Europe/Istanbul','<+03>-3'],['Europe/Moscow','MSK-3'],['Asia/Jerusalem','IST-2IDT,M3.4.4/26,M10.5.0'],['Africa/Cairo','EET-2EEST,M4.5.5/0,M10.5.4/24'],
['Africa/Johannesburg','SAST-2'],['Africa/Lagos','WAT-1'],['Africa/Nairobi','EAT-3'],['Asia/Dubai','<+04>-4'],['Asia/Kolkata','IST-5:30'],['Asia/Bangkok','<+07>-7'],
['Asia/Singapore','<+08>-8'],['Asia/Shanghai','CST-8'],['Asia/Taipei','CST-8'],['Asia/Manila','PST-8'],['Asia/Jakarta','WIB-7'],['Asia/Karachi','PKT-5'],['Asia/Dhaka','<+06>-6'],['Asia/Hong_Kong','HKT-8'],['Asia/Tokyo','JST-9'],['Asia/Seoul','KST-9'],['Australia/Perth','AWST-8'],
['Australia/Adelaide','ACST-9:30ACDT,M10.1.0,M4.1.0/3'],['Australia/Brisbane','AEST-10'],['Australia/Sydney','AEST-10AEDT,M10.1.0,M4.1.0/3'],['Australia/Melbourne','AEST-10AEDT,M10.1.0,M4.1.0/3'],
['Pacific/Auckland','NZST-12NZDT,M9.5.0,M4.1.0/3'],['America/St_Johns','NST3:30NDT,M3.2.0,M11.1.0'],['America/Halifax','AST4ADT,M3.2.0,M11.1.0'],['America/New_York','EST5EDT,M3.2.0,M11.1.0'],
['America/Toronto','EST5EDT,M3.2.0,M11.1.0'],['America/Chicago','CST6CDT,M3.2.0,M11.1.0'],['America/Denver','MST7MDT,M3.2.0,M11.1.0'],['America/Edmonton','MST7MDT,M3.2.0,M11.1.0'],['America/Winnipeg','CST6CDT,M3.2.0,M11.1.0'],['America/Phoenix','MST7'],
['America/Los_Angeles','PST8PDT,M3.2.0,M11.1.0'],['America/Vancouver','PST8PDT,M3.2.0,M11.1.0'],['America/Anchorage','AKST9AKDT,M3.2.0,M11.1.0'],['Pacific/Honolulu','HST10'],
['America/Mexico_City','CST6'],['America/Bogota','<-05>5'],['America/Lima','<-05>5'],['America/Santiago','<-04>4<-03>,M9.1.6/24,M4.1.6/24'],['America/Sao_Paulo','<-03>3'],
['America/Argentina/Buenos_Aires','<-03>3']];
function tzInit(cur){const s=$('tzsel'),bz=Intl.DateTimeFormat().resolvedOptions().timeZone;let sel=-1;
 TZ.forEach((t,i)=>{const o=document.createElement('option');o.value=t[1];o.textContent=t[0].replace(/_/g,' ');s.appendChild(o);
  if(t[1]===cur&&(sel<0||t[0]===bz))sel=i});
 const c=document.createElement('option');c.value='';c.textContent='Custom (POSIX TZ)…';s.appendChild(c);
let guess='';
 if(cur==='UTC0'&&bz){const i=TZ.findIndex(t=>t[0]===bz);if(i>=0){sel=i;$('tzhint').hidden=false}
  else{const o=-new Date().getTimezoneOffset(),h=Math.trunc(Math.abs(o)/60),m=Math.abs(o)%60;
   if(o){const n=(o>0?'+':'-')+String(h).padStart(2,'0')+(m?String(m).padStart(2,'0'):'');
    guess='<'+n+'>'+(o>0?'-':'')+h+(m?':'+String(m).padStart(2,'0'):'');$('tzhint').hidden=false}}}
 if(sel>=0)s.selectedIndex=sel;else{s.value='';$('tzc').value=guess||cur}tzSync()}
function tzSync(){const s=$('tzsel');$('tzcw').hidden=s.value!=='';if(s.value)$('tzc').value=s.value}
window.addEventListener('DOMContentLoaded',()=>{cv=$('cv');cx=cv.getContext('2d');let d=null;
 cv.onpointerdown=e=>{d={x:e.clientX,y:e.clientY};cv.setPointerCapture(e.pointerId)};
 cv.onpointermove=e=>{if(!d)return;const k=W/cv.clientWidth;ox+=(e.clientX-d.x)*k;oy+=(e.clientY-d.y)*k;d={x:e.clientX,y:e.clientY};draw()};
 cv.onpointerup=cv.onpointercancel=()=>d=null;
 cv.onwheel=e=>{e.preventDefault();const z=$('zoom');z.value=Math.min(4,Math.max(1,+z.value-e.deltaY/500));zoom(+z.value)}});
</script>
)html";

void handle_display_page() {
  auto names = photos_list();
  // Streamed in pieces: with many photos one big String wouldn't fit the heap.
  srv->setContentLength(CONTENT_LENGTH_UNKNOWN);
  srv->send(200, "text/html; charset=utf-8", "");
  srv->sendContent(portal_page_head());
  srv->sendContent_P(DISPLAY_EXTRA);
  String b;
  b.reserve(2048);
  b += F("<p class=sub><a href=/>&larr; Back</a></p>");

  // --- Photos
  b += F("<div class=card><h2>Screensaver photos</h2><p class=muted>");
  b += String(names.size()) + (names.size() == 1 ? " photo" : " photos");
  if (photos_fs()) {
    b += " &middot; stored on ";
    b += photos_storage_name();
    b += " &middot; " + fmt_bytes(photos_free_bytes()) + " free";
  } else {
    b += " &middot; <span class=err>no storage available</span>";
  }
  b += F("</p><label class='btn ghost' style='margin-top:4px'>Add photos<input type=file accept='image/*' multiple hidden onchange=pick(event)></label>"
         "<div id=ed hidden><canvas id=cv width=320 height=240></canvas>"
         "<label>Zoom</label><input id=zoom type=range min=1 max=4 step=0.01 value=1 oninput=zoom(+this.value)>"
         "<p class=muted>Drag to position. <span id=cnt></span></p>"
         "<div class=row><button type=button class='btn ghost' onclick=next()>Skip</button>"
         "<button type=button id=upb class=btn onclick=up()>Upload</button></div></div>"
         "<div class=grid>");
  srv->sendContent(b);
  b = "";
  for (auto& n : names) {
    String e = portal_esc(n);  // names are [A-Za-z0-9_.-] anyway
    b += "<div class=ph><img loading=lazy src='/photo?n=" + e + "'><button type=button title=Delete onclick=\"del('" + e +
         "',this)\">&times;</button></div>";
    if (b.length() > 1500) {
      srv->sendContent(b);
      b = "";
    }
  }
  b += F("</div>");
  if (names.size() >= PHOTO_MAX_COUNT)
    b += F("<p class=muted>That's the maximum of " TOSTR(PHOTO_MAX_COUNT) " photos; delete some to add more.</p>");
  if (names.empty()) b += F("<p class=muted>No photos yet. Without photos the screensaver shows a drifting clock.</p>");
  b += F("</div>");

  srv->sendContent(b);
  b = "";

  // --- Settings form
  const Settings& s = g_settings;
  b += F("<form method=post action=/display><div class=card><h2>Screensaver</h2>"
         "<label class=chk><input type=checkbox name=saver value=1");
  if (s.saver_enabled) b += " checked";
  b += F("> Show photos when idle</label><div class=two><div><label>Start after</label><select name=delay>");
  const int delays[] = {30, 60, 120, 180, 300, 600, 900, 1800};
  const char* delay_names[] = {"30 seconds", "1 minute", "2 minutes", "3 minutes", "5 minutes", "10 minutes", "15 minutes", "30 minutes"};
  int cur_delay = s.saver_delay_s;
  bool found = false;
  for (int i = 0; i < 8; ++i) found |= delays[i] == cur_delay;
  if (!found) cur_delay = 180;
  for (int i = 0; i < 8; ++i) b += option(delays[i], delay_names[i], cur_delay);
  b += F("</select></div><div><label>Each photo for</label><select name=photo>");
  const int secs[] = {5, 10, 20, 30, 60, 120, 300, 600};
  const char* sec_names[] = {"5 seconds", "10 seconds", "20 seconds", "30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes"};
  int cur_secs = s.photo_secs;
  found = false;
  for (int i = 0; i < 8; ++i) found |= secs[i] == cur_secs;
  if (!found) cur_secs = 20;
  for (int i = 0; i < 8; ++i) b += option(secs[i], sec_names[i], cur_secs);
  b += F("</select></div></div><p class=muted>While music plays, the album art (or a small equalizer) sits in a corner. "
         "Tap the screen to go back to Now Playing.</p></div>");

  b += F("<div class=card><h2>Quiet hours</h2><label class=chk><input type=checkbox name=quiet value=1");
  if (s.quiet_enabled) b += " checked";
  b += F("> Turn the screen off at night</label><div class=two><div><label>From</label><input type=time name=from value=");
  b += hhmm(s.quiet_start);
  b += F("></div><div><label>To</label><input type=time name=to value=");
  b += hhmm(s.quiet_end);
  b += F("></div></div><p class=muted>The backlight goes fully off. A tap wakes the screen; it goes dark again "
         "after a minute without touches.</p>"
         "<label>Time zone</label><select id=tzsel onchange=tzSync() data-cur=\"");
  b += portal_esc(s.tz);
  b += F("\"></select>"
         "<div id=tzcw hidden><label>POSIX TZ string</label><input id=tzc name=tz spellcheck=false></div>"
         "<p id=tzhint class=muted hidden>Pre-selected from this browser's time zone; save to apply.</p>"
         "<p class=muted>Device time: <b>");
  String now = clock_text();
  b += now.length() ? now : String("not synced yet");
  b += F("</b></p></div><button class=btn>Save</button></form><script>tzInit($('tzsel').dataset.cur)</script>");
  b += portal_page_foot();
  srv->sendContent(b);
  srv->sendContent("");  // end of chunked response
}

void handle_display_save() {
  bool saver = srv->hasArg("saver");
  bool quiet = srv->hasArg("quiet");
  uint16_t delay_s = srv->arg("delay").toInt();
  uint16_t photo_s = srv->arg("photo").toInt();
  uint16_t from = parse_hhmm(srv->arg("from"), g_settings.quiet_start);
  uint16_t to = parse_hhmm(srv->arg("to"), g_settings.quiet_end);
  String tz = srv->arg("tz");
  tz.trim();
  if (tz.length() > 60) tz = "";
  settings_save_display(saver, delay_s ? delay_s : 180, photo_s ? photo_s : 20, quiet, from, to, tz);
  clock_request_tz();  // applied by the UI task, which is the one reading the clock
  srv->sendHeader("Location", "/display");
  srv->send(303);
}

void handle_photo_get() {
  String n = srv->arg("n");
  fs::FS* fs = photos_fs();
  if (!fs || !photos_valid_name(n)) {
    srv->send(404, "text/plain", "Not found");
    return;
  }
  fs::File f = fs->open(photos_path(n), "r");
  if (!f) {
    srv->send(404, "text/plain", "Not found");
    return;
  }
  srv->sendHeader("Cache-Control", "max-age=86400");
  srv->streamFile(f, "image/jpeg");
  f.close();
}

void handle_photo_delete() {
  // LittleFS refuses to delete a file that's open (e.g. being drawn right now).
  if (photos_remove(srv->arg("n"))) srv->send(200, "text/plain", "OK");
  else srv->send(409, "text/plain", "Couldn't delete");
}

void upload_abort(const String& why) {
  if (up_error.isEmpty()) up_error = why;
  if (up_file) up_file.close();
  if (up_name.length() && photos_fs()) photos_fs()->remove(photos_path(up_name));
  up_name = "";
}

void handle_upload_chunk() {
  HTTPUpload& u = srv->upload();
  switch (u.status) {
    case UPLOAD_FILE_START:
      up_error = "";
      up_size = 0;
      up_name = "";
      up_done = "";
      if (!photos_fs()) {
        up_error = "No photo storage on the device";
        return;
      }
      if (photos_list().size() >= PHOTO_MAX_COUNT) {
        up_error = "That's the maximum of " TOSTR(PHOTO_MAX_COUNT) " photos \xE2\x80\x94 delete some first";
        return;
      }
      if (photos_free_bytes() < 80 * 1024) {
        up_error = "Storage is full \xE2\x80\x94 delete some photos first";
        return;
      }
      up_name = photos_new_name();
      up_file = photos_fs()->open(photos_path(up_name), "w");
      if (!up_file) upload_abort("Couldn't create the file");
      break;

    case UPLOAD_FILE_WRITE:
      if (!up_file) return;
      if (up_size == 0 && (u.currentSize < 2 || u.buf[0] != 0xFF || u.buf[1] != 0xD8)) {
        upload_abort("Not a JPEG image");
        return;
      }
      up_size += u.currentSize;
      if (up_size > PHOTO_MAX_BYTES) {
        upload_abort("Photo is too large");
        return;
      }
      if (up_file.write(u.buf, u.currentSize) != u.currentSize) upload_abort("Write failed (storage full?)");
      break;

    case UPLOAD_FILE_END:
      if (!up_file) return;
      up_file.close();
      if (up_size == 0) {
        upload_abort("Empty upload");
        return;
      }
      if (const char* why = photos_check_jpeg(up_name)) {
        upload_abort(why);
        return;
      }
      // Done: a late UPLOAD_FILE_ABORTED (client hung up) must not delete it.
      up_done = up_name;
      up_name = "";
      photos_changed();
      break;

    case UPLOAD_FILE_ABORTED:
      upload_abort("Upload interrupted");
      break;
  }
}

void handle_upload_done() {
  if (up_error.length()) srv->send(400, "text/plain", up_error);
  else if (up_done.isEmpty()) srv->send(400, "text/plain", "No file received");
  else srv->send(200, "text/plain", up_done);
  up_done = "";
}

}  // namespace

void portal_display_routes(WebServer& server) {
  srv = &server;
  server.on("/display", HTTP_GET, handle_display_page);
  server.on("/display", HTTP_POST, handle_display_save);
  server.on("/photo", HTTP_GET, handle_photo_get);
  server.on("/photos/delete", HTTP_POST, handle_photo_delete);
  server.on("/photos", HTTP_POST, handle_upload_done, handle_upload_chunk);
}
