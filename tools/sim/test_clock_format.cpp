// Tests for src/clock_format.*: the clock's "HH:MM" and the screensaver's date line.
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "clock_format.h"

static int fails = 0;

static void hhmm_is(int minutes, const char* want) {
  char out[8];
  clock_format_hhmm(minutes, out, sizeof out);
  if (strcmp(out, want)) printf("hhmm(%d) = \"%s\", want \"%s\"\n", minutes, out, want), ++fails;
}

static void date_is(int wday, int mday, int mon, const char* want) {
  struct tm t;
  memset(&t, 0, sizeof t);
  t.tm_wday = wday;
  t.tm_mday = mday;
  t.tm_mon = mon;
  char out[24];
  clock_format_date(t, out, sizeof out);
  if (strcmp(out, want)) printf("date(%d,%d,%d) = \"%s\", want \"%s\"\n", wday, mday, mon, out, want), ++fails;
}

int main() {
  hhmm_is(0, "00:00");
  hhmm_is(7 * 60 + 5, "07:05");
  hhmm_is(23 * 60 + 59, "23:59");

  date_is(0, 20, 11, "Sun, 20 Dec");
  date_is(5, 5, 11, "Fri, 5 Dec");
  date_is(3, 1, 0, "Wed, 1 Jan");

  // Exactly enough room for "HH:MM", and a short buffer is cut, never overrun.
  char six[6];
  clock_format_hhmm(21 * 60 + 47, six, sizeof six);
  if (strcmp(six, "21:47")) printf("6-byte buffer got \"%s\"\n", six), ++fails;
  char guard[8] = {'x', 'x', 'x', 'x', 'x', 'x', 'x', 0};
  clock_format_hhmm(21 * 60 + 47, guard, 4);
  if (guard[3] != 0 || guard[4] != 'x') printf("4-byte buffer: not cut at 3 chars or overrun\n"), ++fails;

  printf(fails ? "clock_format_test: %d check(s) failed\n" : "clock_format_test: all checks passed\n", fails);
  return fails ? 1 : 0;
}
