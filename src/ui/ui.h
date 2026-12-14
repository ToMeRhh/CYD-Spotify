#pragma once

// Builds all screens. Call once after display_init().
void ui_init();
// Applies model changes to the widgets. Call from the LVGL loop.
void ui_update();
