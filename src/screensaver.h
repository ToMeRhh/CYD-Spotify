#pragma once

// Photo screensaver and quiet hours. Runs on the UI task (Arduino loop).
//
// While active it draws straight to the panel, so the loop must not call
// lv_timer_handler() (LVGL would paint over the photos). A tap exits to
// Now Playing.
void saver_loop();
bool saver_active();
