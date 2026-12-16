// Host stand-in for the bits of Arduino.h the UI code uses (tools/sim only).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

using std::max;
using std::min;

uint32_t millis();

template <typename T, typename L, typename H>
inline T constrain(T v, L lo, H hi) { return v < lo ? (T)lo : v > hi ? (T)hi : v; }
