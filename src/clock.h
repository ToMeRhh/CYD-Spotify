#pragma once
#include <Arduino.h>

// Local time from NTP, using the POSIX time zone in g_settings.tz.
void clock_begin();                    // start SNTP (call once Wi-Fi is up)
void clock_request_tz();               // g_settings.tz changed: apply it from the UI task
void clock_poll();                     // UI task: applies a pending time-zone change
bool clock_valid();                    // true once NTP has set the clock
int clock_minutes();                   // local minutes after midnight, -1 if unknown
bool clock_in_quiet_hours();           // inside the configured quiet hours right now
String clock_text();                   // "HH:MM", or "" if unknown
