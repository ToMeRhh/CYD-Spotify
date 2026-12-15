// Host stand-in for include/lv_assert_hook.h (tools/sim only).
#pragma once
#include <stdio.h>
#include <stdlib.h>
static inline void lv_assert_restart(void) {
  fprintf(stderr, "[lvgl] assert\n");
  abort();
}
