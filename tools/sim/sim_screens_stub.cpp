// Empty stand-ins for the Setup, Library and Devices screens, for the checks in
// tools/sim/render.cpp (tools/sim/shots.cpp builds the real ones).
#include "ui/ui_internal.h"

lv_obj_t* setup_create() { return lv_obj_create(nullptr); }
void setup_update() {}
lv_obj_t* lib_create() { return lv_obj_create(nullptr); }
void lib_on_show() {}
void lib_on_hide() {}
void lib_update(int) {}
lv_obj_t* dev_create() { return lv_obj_create(nullptr); }
void dev_on_show() {}
void dev_update() {}
void dev_update_volume(const PlaybackState&) {}
