#pragma once
#include <stddef.h>
#include <stdint.h>
#include "tracks.h"

// Reads the gzip-compressed readsb trace that adsb.lol returns for one aircraft.

// Unpacked text with a terminating 0, to be released with free(). Null if damaged,
// larger than maxSize, or out of memory.
char* gunzip(const uint8_t* data, size_t length, size_t maxSize);

// Keeps points from before untilEpoch (Unix time), relative to the radar centre.
bool parseTrace(const char* json, double untilEpoch, float homeLat, float homeLon, History& out);

// "Sun, 27 Dec 2026 00:12:33 GMT" to Unix time, 0 if invalid.
double parseHttpDate(const char* text);
