#include "mem_report.h"

#include <esp_heap_caps.h>

namespace {
constexpr int MAX_MARKS = 8;
struct Mark {
  const char* stage;
  uint32_t free, largest;
};
Mark marks[MAX_MARKS];
volatile int n_marks = 0;
}  // namespace

uint32_t mem_free() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
uint32_t mem_largest() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

void mem_mark(const char* stage) {
  uint32_t f = mem_free(), l = mem_largest();
  Serial.printf("[mem] %-10s free %u KB, largest block %u KB\n", stage, (unsigned)(f / 1024), (unsigned)(l / 1024));
  for (int i = 0; i < n_marks; ++i)
    if (marks[i].stage == stage) return;  // keep the first time only
  if (n_marks < MAX_MARKS) {
    marks[n_marks] = {stage, f, l};
    n_marks = n_marks + 1;
  }
}

String mem_summary() {
  char buf[64];
  snprintf(buf, sizeof buf, "Memory: %u KB free, largest block %u KB", (unsigned)(mem_free() / 1024),
           (unsigned)(mem_largest() / 1024));
  String s = buf;
  for (int i = 0; i < n_marks; ++i) {
    snprintf(buf, sizeof buf, "%s %s %u/%u", i ? "," : " &middot; at", marks[i].stage,
             (unsigned)(marks[i].free / 1024), (unsigned)(marks[i].largest / 1024));
    s += buf;
  }
  return s;
}
