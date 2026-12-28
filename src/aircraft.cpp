#include "aircraft.h"
#include <math.h>

namespace {
constexpr float RAD = 0.01745329252f;
// A silent aircraft must not glide on forever.
constexpr uint32_t MAX_EXTRAPOLATE_MS = 30000;
}

float Relative::distanceNm() const { return sqrtf(eastNm * eastNm + northNm * northNm); }

float Relative::bearingDeg() const {
  float b = atan2f(eastNm, northNm) / RAD;
  return b < 0 ? b + 360 : b;
}

// Flat-earth approximation: well under a pixel of error at these ranges.
Relative relativeTo(const Aircraft& a, float homeLat, float homeLon, uint32_t nowMs) {
  float dLon = a.lon - homeLon;
  if (dLon > 180) dLon -= 360;
  if (dLon < -180) dLon += 360;
  float midLat = (a.lat + homeLat) * 0.5f * RAD;
  Relative r{dLon * 60 * cosf(midLat), (a.lat - homeLat) * 60};

  if (a.trackDeg < 0) return r;
  int32_t age = (int32_t)(nowMs - a.positionMs);
  if (age < 0) age = 0;
  if (age > (int32_t)MAX_EXTRAPOLATE_MS) age = MAX_EXTRAPOLATE_MS;
  float travelled = a.speedKt * age / 3600000.0f;
  r.eastNm += travelled * sinf(a.trackDeg * RAD);
  r.northNm += travelled * cosf(a.trackDeg * RAD);
  return r;
}
