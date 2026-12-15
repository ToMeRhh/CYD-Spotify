#include "https_client.h"

#include <WiFi.h>
#include <lwip/sockets.h>

#include "mem_report.h"

// Mozilla root CA bundle compiled into the Arduino-ESP32 core (ESP-IDF esp_crt_bundle).
extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[] asm("_binary_x509_crt_bundle_end");

static constexpr uint32_t TIMEOUT_MS = 10000;
static constexpr uint32_t REUSED_GET_TIMEOUT_MS = 5000;
static constexpr uint32_t IDLE_REUSE_MS = 45000;

// True once the server has closed (or reset) the TCP connection and every byte
// it sent has been read off the socket. Asked of the socket itself because TLS
// can hide it: with ESP-IDF's dynamic buffers, mbedTLS reports a closed
// connection as "no data yet", so connected() stays true and a request sent into
// it would only fail at the timeout.
static bool socket_closed(NetworkClient* c) {
  int fd = c->fd();
  if (fd < 0) return true;
  uint8_t b;
  int r = lwip_recv(fd, &b, 1, MSG_PEEK | MSG_DONTWAIT);
  if (r > 0) return false;
  if (r == 0) return true;
  return errno != EAGAIN && errno != EWOULDBLOCK;
}

// ---------------------------------------------------------------------------
// BodyStream
// ---------------------------------------------------------------------------

void BodyStream::begin(NetworkClient* c, int32_t content_length, bool chunked, uint32_t timeout_ms) {
  c_ = c;
  chunked_ = chunked;
  timeout_ms_ = timeout_ms;
  pos_ = len_ = 0;
  error_ = false;
  if (chunked) {
    remaining_ = 0;
    done_ = false;
  } else if (content_length >= 0) {
    remaining_ = content_length;
    done_ = content_length == 0;
  } else {
    remaining_ = -1;  // read until the server closes
    done_ = false;
  }
}

int BodyStream::raw_read_byte() {
  uint32_t deadline = millis() + timeout_ms_;
  while (!c_->available()) {
    if (!c_->connected() || socket_closed(c_) || (int32_t)(millis() - deadline) > 0) return -1;
    delay(1);
  }
  return c_->read();
}

bool BodyStream::next_chunk() {
  // Each chunk: "<hex size>[;ext]\r\n<data>\r\n"; final chunk has size 0.
  String line;
  for (;;) {
    int ch = raw_read_byte();
    if (ch < 0) return fail();
    if (line.length() > 64) return fail();
    if (ch == '\n') {
      line.trim();
      if (line.length()) break;  // skip the CRLF that trails the previous chunk
      continue;
    }
    line += (char)ch;
  }
  int semi = line.indexOf(';');
  if (semi >= 0) line = line.substring(0, semi);
  char* end = nullptr;
  remaining_ = strtol(line.c_str(), &end, 16);
  if (end == line.c_str() || remaining_ < 0) return fail();
  if (remaining_ == 0) {
    // Consume optional trailers up to the blank line.
    String t;
    for (;;) {
      int ch = raw_read_byte();
      if (ch < 0) return fail();
      if (ch == '\n') {
        t.trim();
        if (t.isEmpty()) break;
        t = "";
      } else {
        t += (char)ch;
      }
    }
    done_ = true;
    return false;
  }
  return true;
}

bool BodyStream::fill() {
  if (pos_ < len_) return true;
  if (done_ || !c_) return false;
  if (chunked_ && remaining_ == 0) {
    if (!next_chunk()) return false;
  }
  size_t want = sizeof(buf_);
  if (remaining_ >= 0 && (int64_t)want > remaining_) want = (size_t)remaining_;
  uint32_t deadline = millis() + timeout_ms_;
  int n = 0;
  while (n <= 0) {
    int avail = c_->available();
    if (avail > 0) {
      n = c_->read(buf_, min((size_t)avail, want));
      if (n > 0) break;
    }
    if ((!c_->connected() || socket_closed(c_)) && c_->available() <= 0) {
      // A closed connection is only a normal end for bodies without a length.
      if (remaining_ < 0 && !chunked_) {
        done_ = true;
        return false;
      }
      return fail();
    }
    if ((int32_t)(millis() - deadline) > 0) return fail();
    delay(1);
  }
  pos_ = 0;
  len_ = n;
  if (remaining_ >= 0) {
    remaining_ -= n;
    if (!chunked_ && remaining_ == 0) done_ = true;
  }
  return true;
}

int BodyStream::available() {
  if (pos_ < len_) return len_ - pos_;
  return done_ ? 0 : 1;  // "maybe more"; read() blocks with a timeout
}

int BodyStream::read() {
  if (!fill()) return -1;
  return buf_[pos_++];
}

int BodyStream::peek() {
  if (!fill()) return -1;
  return buf_[pos_];
}

size_t BodyStream::readBytes(char* out, size_t length) {
  size_t got = 0;
  while (got < length) {
    if (!fill()) break;
    size_t n = min(length - got, len_ - pos_);
    memcpy(out + got, buf_ + pos_, n);
    pos_ += n;
    got += n;
  }
  return got;
}

void BodyStream::drain() {
  while (fill()) pos_ = len_;
}

// ---------------------------------------------------------------------------
// HttpsClient
// ---------------------------------------------------------------------------

// Open sessions. Each costs ~35-45 KB (Arduino-ESP32's mbedTLS keeps two 16 KB
// record buffers per session), so before a new handshake the other hosts'
// sessions are closed unless there's clearly room for both.
static constexpr int MAX_OPEN = 4;
static constexpr uint32_t HANDSHAKE_RESERVE = 40 * 1024;
static HttpsClient* s_open[MAX_OPEN] = {};

static void forget(HttpsClient* c) {
  for (auto& o : s_open)
    if (o == c) o = nullptr;
}

// mbedTLS allocation failures: SSL (-0x7F00), X509 (-0x2880), PK/bignum (-0x3F80, -0x0010).
static bool is_out_of_memory(int code) {
  return code == -0x7F00 || code == -0x2880 || code == -0x3F80 || code == -0x0010;
}

// Closes the other hosts' sessions. Returns true if any was open.
bool HttpsClient::close_others() {
  bool any = false;
  for (auto* o : s_open)
    if (o && o != this) {
      o->stop();
      any = true;
    }
  return any;
}

HttpsClient::HttpsClient(const char* host, bool tls)
    : host_(host), tls_(tls), sock_(tls ? (NetworkClient*)new NetworkClientSecure() : new NetworkClient()) {}

HttpsClient::~HttpsClient() {
  forget(this);
  delete sock_;
}

void HttpsClient::stop() {
  sock_->stop();
  body_.begin(nullptr, 0, false, TIMEOUT_MS);  // nothing left to read on a closed session
  forget(this);
}

bool HttpsClient::ensure_connected() {
  if (sock_->connected()) return true;
  sock_->stop();
  if (tls_ && (mem_largest() < HANDSHAKE_RESERVE || mem_free() < HANDSHAKE_RESERVE + 20 * 1024))
    close_others();
  if (WiFi.status() != WL_CONNECTED) {
    last_error_ = "Wi-Fi not connected";
    return false;
  }
  IPAddress ip;
  if (!WiFi.hostByName(host_, ip)) {
    last_error_ = String("DNS lookup of ") + host_ + " failed";
    log_e("%s", last_error_.c_str());
    return false;
  }
  if (!tls_) {
    if (!sock_->connect(ip, 80, TIMEOUT_MS)) {
      last_error_ = String("connection to ") + host_ + " failed";
      log_e("%s", last_error_.c_str());
      return false;
    }
    sock_->setNoDelay(true);
    return true;
  }
  auto* tls = static_cast<NetworkClientSecure*>(sock_);
  tls->setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
  tls->setHandshakeTimeout(12);
  uint32_t t0 = millis();
  bool connected = tls->connect(host_, 443, TIMEOUT_MS);
  char msg[96] = "";
  int code = connected ? 0 : tls->lastError(msg, sizeof msg);
  if (!connected && is_out_of_memory(code) && close_others()) {
    // Another session's buffers were in the way: try again without them.
    tls->stop();
    connected = tls->connect(host_, 443, TIMEOUT_MS);
    code = connected ? 0 : tls->lastError(msg, sizeof msg);
  }
  tls_ms_ = millis() - t0;
  if (!connected) {
    tls->stop();  // free what the failed handshake allocated before reporting memory
    last_error_ = String("secure connection to ") + host_ + " failed: ";
    last_error_ += code ? String(msg) + " (" + code + ")" : String("timed out or refused");
    last_error_ += "; free memory " + String(mem_free() / 1024) + " KB, largest block " +
                   String(mem_largest() / 1024) + " KB";
    log_e("%s", last_error_.c_str());
    return false;
  }
  forget(this);
  for (auto& o : s_open)
    if (!o) {
      o = this;
      break;
    }
  return true;
}

bool HttpsClient::read_line(String& out, uint32_t deadline) {
  out = "";
  for (;;) {
    while (!sock_->available()) {
      if (!sock_->connected() || socket_closed(sock_) || (int32_t)(millis() - deadline) > 0) return false;
      delay(1);
    }
    int ch = sock_->read();
    if (ch < 0) return false;
    if (ch == '\n') {
      if (out.endsWith("\r")) out.remove(out.length() - 1);
      return true;
    }
    if (out.length() < 1024) out += (char)ch;
  }
}

// Every request is logged on the serial port with its time, how long a new TLS
// session took (if one was needed) and free memory: that's how slowness shows up.
int HttpsClient::request(const char* method, const String& path, const String& headers,
                         const char* content_type, const uint8_t* body, size_t body_len) {
  uint32_t t0 = millis();
  tls_ms_ = 0;
  int st = request_impl(method, path, headers, content_type, body, body_len);
  String p = path.length() > 48 ? path.substring(0, 48) + "..." : path;
  Serial.printf("[http] %s %s %s -> %d in %u ms", host_, method, p.c_str(), st, (unsigned)(millis() - t0));
  if (tls_ms_) Serial.printf(" (new TLS session %u ms)", (unsigned)tls_ms_);
  if (!tls_) Serial.print(" (plain HTTP)");
  Serial.printf(", free %u/%u KB\n", (unsigned)(mem_free() / 1024), (unsigned)(mem_largest() / 1024));
  return st;
}

int HttpsClient::request_impl(const char* method, const String& path, const String& headers,
                              const char* content_type, const uint8_t* body, size_t body_len) {
  // Leftovers of a previous response would corrupt this one: finish reading it,
  // and if it couldn't be read cleanly, don't trust the connection any more.
  if (!body_.finished()) body_.drain();
  if (body_.failed()) {
    sock_->stop();
    body_.begin(nullptr, 0, false, TIMEOUT_MS);
  }
  if (!keep_alive_) {
    sock_->stop();
    keep_alive_ = true;
  }
  // Servers and routers drop idle connections, sometimes without telling us, and
  // a request sent into such a connection only fails after the full timeout.
  if (sock_->connected() && millis() - last_used_ > IDLE_REUSE_MS) sock_->stop();

  last_error_ = "";
  for (int attempt = 0; attempt < 2; ++attempt) {
    // Anything waiting on an idle connection is a leftover or the server's
    // goodbye (reading a TLS close_notify closes the client); then check the
    // socket for a plain close.
    while (sock_->connected() && sock_->available()) sock_->read();
    if (sock_->connected() && socket_closed(sock_)) sock_->stop();
    bool reused = sock_->connected();
    if (!ensure_connected()) return -1;

    String req;
    req.reserve(256 + headers.length());
    req += method;
    req += ' ';
    req += path;
    req += " HTTP/1.1\r\nHost: ";
    req += host_;
    req += "\r\nUser-Agent: CYD-Spotify/1.0\r\nAccept: application/json\r\nConnection: keep-alive\r\n";
    req += headers;
    if (content_type) {
      req += "Content-Type: ";
      req += content_type;
      req += "\r\n";
    }
    bool needs_len = body_len > 0 || strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0 ||
                     strcmp(method, "DELETE") == 0;
    if (needs_len) {
      req += "Content-Length: ";
      req += String((unsigned)body_len);
      req += "\r\n";
    }
    req += "\r\n";

    bool ok = sock_->write((const uint8_t*)req.c_str(), req.length()) == req.length();
    if (ok && body_len) ok = sock_->write(body, body_len) == body_len;

    // A reads-only request on a reused connection is retried on a fresh one
    // sooner: a silently dead connection otherwise costs the full timeout.
    bool idempotent = strcmp(method, "GET") == 0 || strcmp(method, "HEAD") == 0;
    String line;
    uint32_t deadline = millis() + (reused && idempotent ? REUSED_GET_TIMEOUT_MS : TIMEOUT_MS);
    if (ok) ok = read_line(line, deadline);
    deadline = millis() + TIMEOUT_MS;
    if (!ok || !line.startsWith("HTTP/1.")) {
      last_error_ = String("no response from ") + host_;
      sock_->stop();
      if (reused) continue;  // stale keep-alive connection: retry once on a fresh one
      log_e("%s", last_error_.c_str());
      return -2;
    }
    int status = line.substring(9, 12).toInt();

    content_length_ = -1;
    retry_after_ = 0;
    keep_alive_ = true;
    bool chunked = false;
    for (;;) {
      if (!read_line(line, deadline)) {
        last_error_ = String("response from ") + host_ + " was cut off";
        log_e("%s", last_error_.c_str());
        sock_->stop();
        return -3;
      }
      if (line.isEmpty()) break;
      int colon = line.indexOf(':');
      if (colon <= 0) continue;
      String name = line.substring(0, colon);
      name.toLowerCase();
      String value = line.substring(colon + 1);
      value.trim();
      if (name == "content-length") {
        content_length_ = value.toInt();
      } else if (name == "transfer-encoding") {
        value.toLowerCase();
        chunked = value.indexOf("chunked") >= 0;
      } else if (name == "connection") {
        value.toLowerCase();
        keep_alive_ = value != "close";
      } else if (name == "retry-after") {
        retry_after_ = value.toInt();
      }
    }

    bool no_body = status == 204 || status == 304 || strcmp(method, "HEAD") == 0;
    if (no_body) {
      body_.begin(sock_, 0, false, TIMEOUT_MS);
    } else {
      body_.begin(sock_, chunked ? -1 : content_length_, chunked, TIMEOUT_MS);
    }
    if (!keep_alive_ && no_body) sock_->stop();
    last_used_ = millis();
    return status;
  }
  return -2;
}

String HttpsClient::body_string(size_t max_len) {
  String s;
  char tmp[128];
  while (s.length() < max_len) {
    size_t n = body_.readBytes(tmp, sizeof(tmp));
    if (!n) break;
    s.concat(tmp, n);
  }
  body_.drain();
  return s;
}

String url_encode(const String& s) {
  static const char* hex = "0123456789ABCDEF";
  String out;
  out.reserve(s.length() * 3);
  for (size_t i = 0; i < s.length(); ++i) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}
