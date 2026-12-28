#pragma once
#include <stddef.h>
#include "aircraft.h"

// Courses flown, recorded from the normal position updates.

struct TrackPoint { int16_t x, y; };  // 1/100 nm east and north of the radar centre

constexpr int TRACK_POINTS = 24;      // per aircraft; straight flight needs only two
constexpr int FOLLOWED_POINTS = 400;  // for the one being tracked

// Directions, seen from the last fixed point, that pass close to every position since.
struct Cone { float low = 0, high = 0; };

// Adds a position. The last point slides along while one straight line still fits all
// positions to within 0.03 nm. When full, the oldest quarter goes.
void appendPoint(TrackPoint* points, int& count, int capacity, Cone& cone, TrackPoint p);
TrackPoint toTrackPoint(float eastNm, float northNm);

// Earlier course of one aircraft, downloaded when tracking starts.
struct History {
  char hex[8] = "";
  int count = 0;
  TrackPoint points[FOLLOWED_POINTS / 2];
};

uint32_t aircraftId(const char* hex);  // hash, quicker to compare than text

class Tracks {
 public:
  void update(const AircraftList& list, float homeLat, float homeLon);
  void follow(uint32_t id);  // 0 stops
  void prepend(const History& h);
  int get(uint32_t id, const TrackPoint*& points) const;
  // When the recorded course of this aircraft starts, or false if there is none.
  bool startOf(uint32_t id, uint32_t& ms) const;

 private:
  struct Track {
    uint32_t id, firstMs, lastMs;
    int count;
    Cone cone;
    TrackPoint points[TRACK_POINTS];
  };
  const Track* find(uint32_t id) const;
  Track tracks_[MAX_AIRCRAFT] = {};
  uint32_t followedId_ = 0;
  int followedCount_ = 0;
  Cone followedCone_;
  TrackPoint followed_[FOLLOWED_POINTS];
};
