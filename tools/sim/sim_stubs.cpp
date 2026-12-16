// Stand-ins for the firmware parts the sim doesn't build: the network task,
// the display and settings. See tools/sim/render.cpp.
#include "sim.h"

#include "display.h"
#include "net.h"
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

bool sim_flipped = false;
bool sim_web_on = true;
void display_set_flipped(bool f) { sim_flipped = f; }
bool display_flipped() { return sim_flipped; }
void net_set_web_enabled(bool on) { sim_web_on = on; }
bool net_web_enabled() { return sim_web_on; }
