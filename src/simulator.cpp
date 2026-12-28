#include "simulator.h"
#include <math.h>
#include <string.h>
#include "config.h"

namespace simulator {
namespace {
constexpr float RAD = 0.01745329252f;
constexpr float RESPAWN_NM = 105;

struct Plan {
  const char *hex, *callsign, *type;
  float eastNm, northNm;
  int altFt;
  float speedKt, trackDeg, turnDegPerSec;
  int climbFpm;
};

// Invented flights. They include the awkward cases a real feed contains:
// no callsign, no altitude, on the ground, orbiting, and very close together.
const Plan PLANS[] = {
    {"SIM001", "TEST101", "A320", -3, -6, 4200, 190, 65, 0, -900},
    {"SIM002", "TEST202", "B738", 9, 5, 7800, 260, 245, 0, -1500},
    {"SIM003", "TEST33A", "A359", 18, -14, 24000, 430, 310, 0, 1800},
    {"SIM004", "DEMO4", "C172", -2, 3, 1500, 95, 20, 3, 0},
    {"SIM005", "", "", 6, -3, ALT_UNKNOWN, 110, 280, 0, 0},
    {"SIM006", "DEMO66", "B77W", -40, 30, 37000, 480, 120, 0, 0},
    {"SIM007", "DEMO77", "A21N", 35, 42, 35000, 455, 225, 0, 0},
    {"SIM008", "TEST808", "E190", -22, -18, 16500, 340, 50, 0, 2200},
    {"SIM009", "DEMO9", "B744", 70, -10, 39000, 495, 275, 0, 0},
    {"SIM010", "TEST10", "A388", -60, -55, 38000, 490, 40, 0, 0},
    {"SIM011", "HELI11", "EC35", 2, 1.5, 900, 120, 170, 1.5, 0},
    {"SIM012", "TEST12B", "A20N", 19.5, -13, 22000, 425, 305, 0, 1500},
    {"SIM013", "DEMO13", "GLF6", 10, 80, 43000, 470, 190, 0, 0},
    {"SIM014", "TEST14", "B738", 0.6, 0.3, 0, 0, 250, 0, 0},
};
constexpr int COUNT = sizeof(PLANS) / sizeof(PLANS[0]);
static_assert(COUNT <= MAX_AIRCRAFT, "too many simulated aircraft");

Kind kindOf(const char* type) {
  if (!type[0]) return Kind::Unknown;
  if (!strcmp(type, "C172")) return Kind::Light;
  if (!strcmp(type, "EC35")) return Kind::Helicopter;
  static const char* const HEAVY[] = {"A359", "B77W", "B744", "A388"};
  for (const char* heavy : HEAVY)
    if (!strcmp(type, heavy)) return Kind::Heavy;
  return Kind::Airliner;
}

struct State { float east, north, track, alt; } state[COUNT];
uint32_t lastMs = 0;

void advance(int i, float dt) {
  const Plan& p = PLANS[i];
  State& s = state[i];
  s.track = fmodf(s.track + p.turnDegPerSec * dt + 360, 360);
  float nm = p.speedKt * dt / 3600;
  s.east += nm * sinf(s.track * RAD);
  s.north += nm * cosf(s.track * RAD);
  if (p.altFt != ALT_UNKNOWN && p.climbFpm) {
    s.alt += p.climbFpm * dt / 60;
    if (s.alt > 36000) s.alt = 36000;
    if (s.alt < 2000) s.alt = 2000;
  }
  if (s.east * s.east + s.north * s.north > RESPAWN_NM * RESPAWN_NM) {
    // Come back in from the opposite side on the same track.
    s.east *= -0.98f;
    s.north *= -0.98f;
    s.alt = p.altFt;
  }
}

// Level flight reports no climb, even if the plan had one.
int climbNow(int i) {
  if (state[i].alt >= 36000 || state[i].alt <= 2000) return 0;
  return PLANS[i].climbFpm;
}
}  // namespace

void begin(uint32_t nowMs) {
  for (int i = 0; i < COUNT; i++)
    state[i] = {PLANS[i].eastNm, PLANS[i].northNm, PLANS[i].trackDeg, (float)PLANS[i].altFt};
  lastMs = nowMs;
}

void snapshot(AircraftList& out, uint32_t nowMs) {
  // Small steps keep the turning aircraft on proper curves.
  while (nowMs - lastMs > 0) {
    uint32_t step = nowMs - lastMs;
    if (step > 200) step = 200;
    for (int i = 0; i < COUNT; i++) advance(i, step / 1000.0f);
    lastMs += step;
  }
  out.count = COUNT;
  for (int i = 0; i < COUNT; i++) {
    Aircraft& a = out.items[i];
    a = {};
    strncpy(a.hex, PLANS[i].hex, sizeof(a.hex) - 1);
    strncpy(a.callsign, PLANS[i].callsign, sizeof(a.callsign) - 1);
    strncpy(a.type, PLANS[i].type, sizeof(a.type) - 1);
    a.kind = kindOf(PLANS[i].type);
    a.lat = HOME_LAT + state[i].north / 60;
    a.lon = HOME_LON + state[i].east / (60 * cosf((HOME_LAT + a.lat) * 0.5f * RAD));
    a.altFt = PLANS[i].altFt == ALT_UNKNOWN ? ALT_UNKNOWN : (int)state[i].alt;
    a.speedKt = PLANS[i].speedKt;
    a.trackDeg = state[i].track;
    a.climbFpm = climbNow(i);
    a.onGround = PLANS[i].altFt == 0;
    a.positionMs = nowMs;
  }
}
}  // namespace simulator
