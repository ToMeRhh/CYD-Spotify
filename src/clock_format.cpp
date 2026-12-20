#include "clock_format.h"

#include <stdio.h>

// Name tables rather than strftime, so the text doesn't depend on the C locale.
static const char* const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void clock_format_hhmm(int minutes, char* out, size_t n) {
  snprintf(out, n, "%02d:%02d", minutes / 60 % 24, minutes % 60);
}

void clock_format_date(const struct tm& t, char* out, size_t n) {
  snprintf(out, n, "%s, %d %s", DAYS[(unsigned)t.tm_wday % 7], t.tm_mday, MONTHS[(unsigned)t.tm_mon % 12]);
}
