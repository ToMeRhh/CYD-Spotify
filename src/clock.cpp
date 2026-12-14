#include "clock.h"

#include <time.h>

#include "settings.h"

void clock_begin() {
  configTzTime(g_settings.tz.c_str(), "pool.ntp.org", "time.google.com", "time.cloudflare.com");
}

namespace {
volatile bool tz_pending = false;
}

// setenv("TZ") isn't safe while another task is inside localtime_r, so the
// network task only flags the change and the UI task (the clock's reader) applies it.
void clock_request_tz() { tz_pending = true; }

void clock_poll() {
  if (!tz_pending) return;
  tz_pending = false;
  setenv("TZ", g_settings.tz.c_str(), 1);
  tzset();
}

bool clock_valid() { return time(nullptr) > 1700000000; }  // later than Nov 2023

int clock_minutes() {
  if (!clock_valid()) return -1;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return t.tm_hour * 60 + t.tm_min;
}

bool clock_in_quiet_hours() {
  if (!g_settings.quiet_enabled) return false;
  int now = clock_minutes();
  if (now < 0) return false;
  int from = g_settings.quiet_start, to = g_settings.quiet_end;
  if (from == to) return false;
  if (from < to) return now >= from && now < to;
  return now >= from || now < to;  // range wraps past midnight, e.g. 23:00-07:00
}

String clock_text() {
  int m = clock_minutes();
  if (m < 0) return String();
  char buf[8];
  snprintf(buf, sizeof buf, "%02d:%02d", m / 60, m % 60);
  return buf;
}
