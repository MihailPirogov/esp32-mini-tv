#pragma once
#include <stdint.h>
struct Rec { uint32_t off, len, t; };   // one compressed JPEG frame in the PSRAM ring + arrival millis()
