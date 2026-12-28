#include "tracks.h"
#include <math.h>
#include <string.h>

namespace {
constexpr float TOLERANCE = 3;             // 0.03 nm: below one pixel at 5 nm range
constexpr int32_t GAP_MS = 3 * 60 * 1000;  // longer silence starts a new course

}  // namespace

TrackPoint toTrackPoint(float east, float north) {
  auto fit = [](float nm) {
    float v = roundf(nm * 100);
    return (int16_t)(v > 32000 ? 32000 : v < -32000 ? -32000 : v);
  };
  return {fit(east), fit(north)};
}

void appendPoint(TrackPoint* points, int& count, int capacity, Cone& cone, TrackPoint p) {
  if (count) {
    TrackPoint tip = points[count - 1];
    if (hypotf(p.x - tip.x, p.y - tip.y) < TOLERANCE) return;
    // The cone of directions from a to b that pass within the tolerance of b.
    auto coneTo = [](TrackPoint a, TrackPoint b, float& direction) {
      float dx = b.x - a.x, dy = b.y - a.y, d = hypotf(dx, dy);
      direction = atan2f(dy, dx);
      float half = d > TOLERANCE ? asinf(TOLERANCE / d) : 1.5f;
      return Cone{direction - half, direction + half};
    };
    float direction;
    if (count > 1) {
      TrackPoint a = points[count - 2];
      Cone next = coneTo(a, p, direction);
      float middle = (cone.low + cone.high) / 2;
      float turn = 2 * (float)M_PI * roundf((middle - direction) / (2 * (float)M_PI));
      direction += turn;
      bool onward = hypotf(p.x - a.x, p.y - a.y) >= hypotf(tip.x - a.x, tip.y - a.y);
      if (onward && direction >= cone.low && direction <= cone.high) {
        cone.low = fmaxf(cone.low, next.low + turn);
        cone.high = fminf(cone.high, next.high + turn);
        points[count - 1] = p;
        return;
      }
    }
    cone = coneTo(tip, p, direction);
  }
  if (count == capacity) {
    int drop = capacity / 4;
    memmove(points, points + drop, (count - drop) * sizeof(TrackPoint));
    count -= drop;
  }
  points[count++] = p;
}

uint32_t aircraftId(const char* hex) {
  uint32_t h = 2166136261u;
  while (*hex) h = (h ^ (uint8_t)*hex++) * 16777619u;
  return h ? h : 1;  // 0 means "none"
}

const Tracks::Track* Tracks::find(uint32_t id) const {
  if (id)
    for (const Track& t : tracks_)
      if (t.id == id) return &t;
  return nullptr;
}

void Tracks::update(const AircraftList& list, float homeLat, float homeLon) {
  for (int i = 0; i < list.count; i++) {
    const Aircraft& a = list.items[i];
    uint32_t id = aircraftId(a.hex);
    Track* t = const_cast<Track*>(find(id));
    if (t && (int32_t)(a.positionMs - t->lastMs) > GAP_MS) t->count = 0;
    if (!t) {  // take an empty slot, or the one silent for longest
      t = &tracks_[0];
      for (Track& other : tracks_) {
        if (!other.id) { t = &other; break; }
        if ((int32_t)(other.lastMs - t->lastMs) < 0) t = &other;
      }
      t->id = id;
      t->count = 0;
    }
    if (!t->count) t->firstMs = a.positionMs;
    t->lastMs = a.positionMs;
    Relative r = relativeTo(a, homeLat, homeLon, a.positionMs);
    TrackPoint p = toTrackPoint(r.eastNm, r.northNm);
    appendPoint(t->points, t->count, TRACK_POINTS, t->cone, p);
    if (id == followedId_) appendPoint(followed_, followedCount_, FOLLOWED_POINTS, followedCone_, p);
  }
}

void Tracks::follow(uint32_t id) {
  followedId_ = id;
  followedCount_ = 0;
  if (const Track* t = find(id)) {
    followedCount_ = t->count;
    followedCone_ = t->cone;
    memcpy(followed_, t->points, t->count * sizeof(TrackPoint));
  }
}

void Tracks::prepend(const History& h) {
  if (!followedId_ || aircraftId(h.hex) != followedId_) return;  // no longer tracked
  int n = h.count;
  if (n > FOLLOWED_POINTS - followedCount_) n = FOLLOWED_POINTS - followedCount_;
  memmove(followed_ + n, followed_, followedCount_ * sizeof(TrackPoint));
  memcpy(followed_, h.points + h.count - n, n * sizeof(TrackPoint));
  followedCount_ += n;
}

int Tracks::get(uint32_t id, const TrackPoint*& points) const {
  if (id && id == followedId_) {
    points = followed_;
    return followedCount_;
  }
  const Track* t = find(id);
  points = t ? t->points : nullptr;
  return t ? t->count : 0;
}

bool Tracks::startOf(uint32_t id, uint32_t& ms) const {
  const Track* t = find(id);
  if (t) ms = t->firstMs;
  return t;
}
