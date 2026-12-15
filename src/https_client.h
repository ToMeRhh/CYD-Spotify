#pragma once
#include <Arduino.h>
#include <NetworkClientSecure.h>

// Minimal HTTP/1.1 client with keep-alive and chunked decoding, over TLS or,
// for public images, plain TCP (no TLS session: saves ~40 KB and a handshake).
// Responses are exposed as a Stream so ArduinoJson can parse them without
// buffering whole documents in RAM.
class HttpsClient;

class BodyStream : public Stream {
 public:
  int available() override;
  int read() override;
  int peek() override;
  size_t readBytes(char* buffer, size_t length) override;
  size_t write(uint8_t) override { return 0; }
  // Read and discard the rest of the body so the connection can be reused.
  void drain();
  bool finished() const { return done_; }
  // True if the body ended early (timeout, dropped connection, bad chunk framing).
  bool failed() const { return error_; }

 private:
  friend class HttpsClient;
  void begin(NetworkClient* c, int32_t content_length, bool chunked, uint32_t timeout_ms);
  bool fill();
  bool next_chunk();
  bool fail() { done_ = error_ = true; return false; }
  int raw_read_byte();

  NetworkClient* c_ = nullptr;
  bool chunked_ = false;
  bool done_ = true;
  bool error_ = false;
  int64_t remaining_ = 0;  // in current chunk / whole body; -1 = until close
  uint32_t timeout_ms_ = 8000;
  uint8_t buf_[512];
  size_t pos_ = 0, len_ = 0;
};

class HttpsClient {
 public:
  explicit HttpsClient(const char* host, bool tls = true);
  ~HttpsClient();

  // Sends a request and reads the status line and headers.
  // Returns the HTTP status, or a negative value on transport failure.
  // `headers` are extra header lines, each terminated by "\r\n".
  int request(const char* method, const String& path, const String& headers = String(),
              const char* content_type = nullptr, const uint8_t* body = nullptr, size_t body_len = 0);

  BodyStream& body() { return body_; }
  // Reads the full body into a String (for small responses only).
  String body_string(size_t max_len = 4096);
  int32_t content_length() const { return content_length_; }
  uint32_t retry_after_s() const { return retry_after_; }
  // Why the last request() returned a negative value, for error messages and logs.
  const String& last_error() const { return last_error_; }
  void stop();

 private:
  bool ensure_connected();
  bool close_others();
  int request_impl(const char* method, const String& path, const String& headers, const char* content_type,
                   const uint8_t* body, size_t body_len);
  bool read_line(String& out, uint32_t deadline);

  const char* host_;
  bool tls_;
  NetworkClient* sock_;  // NetworkClientSecure when tls_
  BodyStream body_;
  int32_t content_length_ = -1;
  uint32_t retry_after_ = 0;
  bool keep_alive_ = true;
  String last_error_;
  uint32_t tls_ms_ = 0;  // time spent setting up a TLS session in the last request
  uint32_t last_used_ = 0;
};

// Percent-encodes a string for use in URLs and form bodies.
String url_encode(const String& s);
