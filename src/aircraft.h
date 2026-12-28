#pragma once
#include <stdint.h>

constexpr int MAX_AIRCRAFT = 96;  // the nearest ones; memory is tight, see README
constexpr int ALT_UNKNOWN = -100000;
constexpr float TRACK_UNKNOWN = -1;

// What the aircraft says it is; decides its shape on the radar.
enum class Kind : uint8_t { Unknown, Light, Airliner, Heavy, Fast, Helicopter, Glider, Balloon };

struct Aircraft {
  char hex[8];        // ICAO address, the stable identity
  char callsign[9];   // may be empty
  char type[5];       // may be empty
  char registration[11];  // may be empty
  Kind kind;
  float lat, lon;
  int altFt;          // ALT_UNKNOWN if not reported
  float speedKt;
  float trackDeg;     // direction of travel, 0 = north; may be TRACK_UNKNOWN
  int climbFpm;
  bool onGround;
  uint32_t positionMs;  // when lat/lon was valid
};

struct AircraftList {
  Aircraft items[MAX_AIRCRAFT];
  int count = 0;
};

// Position relative to the radar centre, moved forward to nowMs by dead reckoning.
struct Relative {
  float eastNm, northNm;
  float distanceNm() const;
  float bearingDeg() const;  // 0-360
};
Relative relativeTo(const Aircraft& a, float homeLat, float homeLon, uint32_t nowMs);
