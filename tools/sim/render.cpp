// Renders the Now Playing screen in a set of scenarios to tools/sim/out/*.png
// and checks the layout. Exit code 1 if any check fails.
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "sim.h"
#include "ui/ui_internal.h"

namespace {

uint16_t art[ART_SIZE * ART_SIZE];

void show(const char* name, const PlaybackState& pb, bool with_art) {
  now_update_playback(pb);
  if (with_art) {
    for (int y = 0; y < ART_SIZE; ++y)
      for (int x = 0; x < ART_SIZE; ++x)
        art[y * ART_SIZE + x] = (uint16_t)(((31 - x * 31 / ART_SIZE) << 11) | ((y * 63 / ART_SIZE) << 5) | 12);
    now_update_art(art, 0x3A2A18, false);
  } else {
    now_update_art(nullptr, 0, true);
  }
  sim_advance(500);  // let the art fade-in and the background tint finish
  sim_render(name);
}

}  // namespace

int main() {
  sim_init();

  PlaybackState idle;
  memset(&idle, 0, sizeof idle);
  show("idle", idle, false);
  show("californication", sim_pb("Californication", "Red Hot Chili Peppers", true), true);

  int f = sim_failures();
  printf(f ? "render: %d check(s) failed\n" : "render: all checks passed\n", f);
  return f ? 1 : 0;
}
