#pragma once
#include <stdint.h>

// Initialises the panel, touch, backlight and LVGL.
void display_init();

// Runs the 4-corner touch calibration on screen (blocking) and stores the result.
void display_calibrate_touch();

// Turns the picture (and touch) 180 degrees and remembers it. UI task only.
void display_set_flipped(bool flipped);
bool display_flipped();

// Backlight control (0-255). Touch wakes the screen through display_note_activity().
void display_set_brightness(uint8_t level);
void display_note_activity();
uint32_t display_idle_ms();
bool display_is_dimmed();
// apply_brightness=false only updates the flag (the caller manages the backlight).
void display_set_dimmed(bool dimmed, bool apply_brightness = true);

// Direct panel access for the screensaver (only while LVGL is not rendering).
namespace lgfx {
inline namespace v1 {
class LGFX_Device;
}
}  // namespace lgfx
lgfx::LGFX_Device& display_gfx();
bool display_touched();
// Ignore the current touch until the finger is lifted (used after waking).
void display_swallow_touch();
