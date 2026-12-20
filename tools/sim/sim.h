// Shared helpers for the native renderer and tests (tools/sim only).
#pragma once
#include <lvgl.h>

#include "model.h"

extern Cmd sim_last_cmd;
extern int32_t sim_last_arg;
extern int sim_cmd_count;
extern bool sim_flipped;  // display_set_flipped()
extern bool sim_web_on;   // net_set_web_enabled()
extern const char* sim_clock;  // what clock_hhmm() reports; nullptr = time unknown (the default)

void sim_init();                                        // LVGL, 320x240 display, pointer input, ui_init()
void sim_render(const char* name);                      // redraw everything, write tools/sim/out/<name>.png
lv_obj_t* sim_hit(int x, int y);                        // the object a touch at (x, y) would land on
void sim_click(lv_obj_t* obj);                          // PRESSED, RELEASED, CLICKED sent straight to obj
void sim_tap(int x, int y);                             // a real press and release through the input device
void sim_drag(int x0, int y0, int x1, int y1);          // press at (x0,y0), move to (x1,y1) in steps, release
void sim_advance(uint32_t ms);                          // move the clock on, running LVGL timers
void sim_fail(const char* scenario, const char* why);   // record a failure; the program exits 1
int sim_failures();
PlaybackState sim_pb(const char* title, const char* artist, bool playing);
