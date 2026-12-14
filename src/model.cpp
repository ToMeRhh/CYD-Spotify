#include "model.h"

#include <stdarg.h>

AppModel g_model;

static SemaphoreHandle_t s_lock;

void model_init() {
  memset(&g_model, 0, sizeof(g_model));
  s_lock = xSemaphoreCreateRecursiveMutex();
}

void model_lock() { xSemaphoreTakeRecursive(s_lock, portMAX_DELAY); }
void model_unlock() { xSemaphoreGiveRecursive(s_lock); }

void model_toast(const char* fmt, ...) {
  char buf[96];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  ModelGuard g;
  SCOPY(g_model.toast, buf);
  g_model.v_toast++;
}

void model_set_status(AppPhase phase, const char* msg) {
  ModelGuard g;
  g_model.phase = phase;
  SCOPY(g_model.status_msg, msg ? msg : "");
  g_model.v_status++;
}
