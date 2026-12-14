#pragma once
#include <Arduino.h>

// Byte-addressable internal RAM, which is what TLS, JSON and images need.
// (ESP.getFreeHeap() also counts 32-bit-only IRAM, which looks like free
// memory but can't hold any of those.)
uint32_t mem_free();
uint32_t mem_largest();

// Records the free memory after a startup stage and prints it on the serial port.
void mem_mark(const char* stage);

// One line for the web page footer: memory now, plus the startup stages.
String mem_summary();
