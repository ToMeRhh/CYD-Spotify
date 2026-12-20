#pragma once
// Clock text, without Arduino types so tools/sim can build and test it.
#include <stddef.h>
#include <time.h>

// "HH:MM", 24-hour, from minutes after midnight.
void clock_format_hhmm(int minutes, char* out, size_t n);
// "Sun, 20 Dec" (day not zero-padded).
void clock_format_date(const struct tm& t, char* out, size_t n);

// The current local time / date in those formats. Return false and write ""
// while the time is unknown (before NTP). Defined in clock.cpp; tools/sim stubs clock_hhmm.
bool clock_hhmm(char* out, size_t n);
bool clock_date(char* out, size_t n);
