#pragma once
// LVGL asserts (almost always a failed allocation on this RAM-starved board):
// say so on the serial port before restarting, instead of rebooting silently.
#include <esp_heap_caps.h>
#include <esp_rom_sys.h>
#include <esp_system.h>

static inline void lv_assert_restart(void) {
  esp_rom_printf("[lvgl] assert (out of memory?) free %u KB, largest %u KB - restarting\n",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  esp_restart();
}
