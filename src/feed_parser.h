#pragma once
#include <stddef.h>
#include "aircraft.h"

// Reads a readsb-style response ({"ac":[...]} or {"aircraft":[...]}) piece by piece.
// Only one aircraft is held in memory at a time: a full response can be 60 KB or more.
// Works for adsb.fi, adsb.lol and a local readsb aircraft.json.
class FeedParser {
 public:
  void begin(AircraftList* out, float homeLat, float homeLon, uint32_t receivedMs);
  void write(const char* data, size_t length);
  bool complete() const { return depth_ == 0 && sawArray_; }

 private:
  void parseObject();
  void add(const Aircraft& a);

  AircraftList* out_ = nullptr;
  float homeLat_ = 0, homeLon_ = 0;
  uint32_t receivedMs_ = 0;
  int depth_ = 0;
  bool inString_ = false, escaped_ = false, sawArray_ = false;
  bool capturing_ = false;
  size_t length_ = 0;
  char object_[2048];
};
