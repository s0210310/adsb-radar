#pragma once
#include <stddef.h>
#include <stdint.h>

// Country borders and coastlines around the radar, from assets/map.bin (made by
// tools/map/make_map.py). Going through the whole world takes a while, so the visible part
// is kept as pixels and only worked out again when the range or the location changes.
class Outline {
 public:
  void setMap(const uint8_t* data, size_t size);
  // Does nothing if this is what it already holds. radius: of the picture, in pixels.
  void prepare(float homeLat, float homeLon, float rangeNm, int radius);

  // Calls line(x0, y0, x1, y1, coast) for each piece, in pixels right of and below the centre.
  template <typename F> void each(F line) const {
    for (int i = 0, start = 0, coast = 0; i < count_; i++) {
      if (points_[i].x == START) {
        coast = points_[i].y;
        start = i + 1;
      } else if (i > start) {
        line(points_[i - 1].x, points_[i - 1].y, points_[i].x, points_[i].y, coast != 0);
      }
    }
  }
  int size() const { return count_; }

  static constexpr int MAX_POINTS = 2000;

 private:
  static constexpr int8_t START = -128;  // not a point: a new line, y tells if it is a coast
  struct Point { int8_t x, y; };
  bool collect(float gap);
  bool add(int x0, int y0, int x1, int y1, bool coast);

  const uint8_t* map_ = nullptr;
  const uint8_t* end_ = nullptr;
  float lat_ = 0, lon_ = 0, rangeNm_ = 0;
  int radius_ = 0, count_ = 0;
  Point points_[MAX_POINTS];
};

// Shortens a line to the part inside a circle around 0, 0. False if nothing is left.
bool clipToCircle(float& x0, float& y0, float& x1, float& y1, float radius);
