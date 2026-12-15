// Stand-ins for the firmware parts the sim doesn't build: the network task and
// the other screens (each an empty screen). See tools/sim/render.cpp.
#include "sim.h"

#include "ui/ui_internal.h"

Cmd sim_last_cmd = Cmd::Refresh;
int32_t sim_last_arg = 0;
int sim_cmd_count = 0;

void net_send(Cmd cmd, int32_t arg, const char*, int32_t) {
  sim_last_cmd = cmd;
  sim_last_arg = arg;
  ++sim_cmd_count;
}

uint32_t millis() { return lv_tick_get(); }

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
