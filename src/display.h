#pragma once
#include <stdint.h>

// Initialises the panel, touch, backlight and LVGL.
void display_init();

// Runs the 4-corner touch calibration on screen (blocking) and stores the result.
void display_calibrate_touch();

// Backlight control (0-255). Touch wakes the screen through display_note_activity().
void display_set_brightness(uint8_t level);
void display_note_activity();
uint32_t display_idle_ms();
bool display_is_dimmed();
void display_set_dimmed(bool dimmed);
