#include "outline.h"
#include <algorithm>
#include <math.h>
#include <string.h>

namespace {
constexpr float RAD = 0.01745329252f;
constexpr int STEPS = 500;  // per degree
constexpr int WORLD = 360 * STEPS;

int read24(const uint8_t* p) {
  return (int)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8;
}
}  // namespace

bool clipToCircle(float& x0, float& y0, float& x1, float& y1, float radius) {
  float dx = x1 - x0, dy = y1 - y0;
  float a = dx * dx + dy * dy;
  if (a <= 0) return false;
  float b = x0 * dx + y0 * dy, c = x0 * x0 + y0 * y0 - radius * radius;
  float root = b * b - a * c;
  if (root <= 0) return false;  // misses the circle
  root = sqrtf(root);
  float from = std::max(0.0f, (-b - root) / a), to = std::min(1.0f, (-b + root) / a);
  if (from >= to) return false;
  x1 = x0 + to * dx, y1 = y0 + to * dy;
  x0 += from * dx, y0 += from * dy;
  return true;
}

void Outline::setMap(const uint8_t* data, size_t size) {
  bool valid = size > 4 && !memcmp(data, "MAP1", 4);
  map_ = valid ? data + 4 : nullptr;
  end_ = valid ? data + size : nullptr;
  rangeNm_ = 0;
  count_ = 0;
}

void Outline::prepare(float lat, float lon, float rangeNm, int radius) {
  if (!map_ || (lat == lat_ && lon == lon_ && rangeNm == rangeNm_ && radius == radius_)) return;
  lat_ = lat, lon_ = lon, rangeNm_ = rangeNm, radius_ = radius;
  // Fjords and archipelagos can have too many points: then leave out more small bends.
  for (float gap = 1.5f; !collect(gap) && gap < 8; gap *= 1.6f) {}
}

bool Outline::add(int x0, int y0, int x1, int y1, bool coast) {
  bool joined = count_ && points_[count_ - 1].x == x0 && points_[count_ - 1].y == y0;
  // A line that goes on in the next piece of the file needs no new start.
  if (joined) {
    int i = count_ - 1;
    while (points_[i].x != START) i--;
    joined = points_[i].y == coast;
  }
  if (count_ + (joined ? 1 : 3) > MAX_POINTS) return false;
  if (!joined) {
    points_[count_++] = {START, (int8_t)coast};
    points_[count_++] = {(int8_t)x0, (int8_t)y0};
  }
  points_[count_++] = {(int8_t)x1, (int8_t)y1};
  return true;
}

bool Outline::collect(float gap) {
  count_ = 0;
  int homeX = lroundf(lon_ * STEPS), homeY = lroundf(lat_ * STEPS);
  float pixelsPerStep = 60.0f / STEPS * radius_ / rangeNm_;
  // Same projection as relativeTo(): the cosine of the latitude halfway.
  float cosine = cosf(lat_ * RAD), slope = -sinf(lat_ * RAD) * 0.5f * RAD / STEPS;
  int reachY = rangeNm_ / 60 * STEPS + 1;
  float farthest = std::min(89.0f, fabsf(lat_) + rangeNm_ / 60);
  int reachX = std::min<float>(WORLD, reachY / cosf(farthest * RAD) + 1);

  for (const uint8_t* p = map_; p + 8 <= end_;) {
    int n = p[6] & 127, reach = p[7] * 32;
    bool coast = p[6] & 128;
    const uint8_t* next = p + 8 + 2 * (n - 1);
    if (n < 2 || next > end_) return true;  // damaged
    int x = read24(p) - homeX, y = read24(p + 3) - homeY;
    if (x > WORLD / 2) x -= WORLD;  // the short way round the world
    if (x < -WORLD / 2) x += WORLD;
    if (abs(y) <= reachY + reach && abs(x) <= reachX + reach) {
      auto px = [&] { return x * (cosine + slope * y) * pixelsPerStep; };
      auto py = [&] { return -y * pixelsPerStep; };
      float fromX = px(), fromY = py();
      const int8_t* step = (const int8_t*)p + 8;
      for (int i = 1; i < n; i++, step += 2) {
        x += step[0], y += step[1];
        float toX = px(), toY = py();
        if (i < n - 1 && fabsf(toX - fromX) < gap && fabsf(toY - fromY) < gap) continue;
        float x0 = fromX, y0 = fromY, x1 = toX, y1 = toY;
        fromX = toX, fromY = toY;
        if (!clipToCircle(x0, y0, x1, y1, radius_)) continue;
        int a = lroundf(x0), b = lroundf(y0), c = lroundf(x1), d = lroundf(y1);
        if ((a != c || b != d) && !add(a, b, c, d, coast)) return false;
      }
    }
    p = next;
  }
  return true;
}
