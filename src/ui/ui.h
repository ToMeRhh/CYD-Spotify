#pragma once
#include <stdint.h>

// Builds all screens. Call once after display_init().
void ui_init();
// Applies model changes to the widgets. Call from the LVGL loop.
void ui_update();

// For the screensaver.
bool ui_now_playing();
const uint16_t* ui_now_art();  // ART_SIZE x ART_SIZE RGB565, or nullptr
void ui_resume_now_playing();  // show Now Playing and repaint everything
void ui_repaint();             // repaint the current screen (after the screensaver)
