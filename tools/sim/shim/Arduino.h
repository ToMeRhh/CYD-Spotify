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
