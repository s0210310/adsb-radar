#pragma once
#include "aircraft.h"

// Stand-in for the live feed: a fresh snapshot per call, like a web request.
namespace simulator {
void begin(uint32_t nowMs);
void snapshot(AircraftList& out, uint32_t nowMs);
}
