#include "radar.h"
#include "palette.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

using Canvas = lgfx::v1::LGFX_Sprite;
using namespace palette;

namespace {
constexpr float RAD = 0.01745329252f;
constexpr int CX = 120, CY = 120;
constexpr int R = 116;  // outer ring, in pixels
constexpr int RANGE_COUNT = 5;
constexpr int RANGES_NM[RANGE_COUNT] = {5, 10, 25, 50, 100};
constexpr int RANGES_KM[RANGE_COUNT] = {10, 20, 50, 100, 200};
constexpr float KM_PER_NM = 1.852f, METRES_PER_FOOT = 0.3048f;
constexpr uint32_t SWEEP_MS = 4000;
constexpr uint32_t PAINT_MS = SWEEP_MS * 3 / 2;  // gone if the beam did not find it again
constexpr int PANEL_HEIGHT = 74;
constexpr int HIDE_GROUND_FROM = 3;  // zoom step: 50 nm or 100 km
constexpr uint32_t FORGET_MS = 60000;  // drop aircraft not heard from for this long

uint32_t altitudeColour(int ft) {
  if (ft == ALT_UNKNOWN) return NO_ALT;
  if (ft < 10000) return LOW_ALT;
  if (ft < 25000) return MID_ALT;
  return HIGH_ALT;
}

float sweepDeg(uint32_t now) { return (now % SWEEP_MS) * 360.0f / SWEEP_MS; }

const char* nameOf(const Aircraft& a) { return a.callsign[0] ? a.callsign : a.hex; }

void point(float deg, float r, int& x, int& y) {
  x = lroundf(CX + r * sinf(deg * RAD));
  y = lroundf(CY - r * cosf(deg * RAD));
}

void drawSweep(Canvas& g, uint32_t now) {
  float lead = sweepDeg(now);
  constexpr float WIDTH = 48.0f / SWEEP_STEPS;  // degrees per brightness step
  int x1, y1, x2, y2;
  point(lead, R, x1, y1);
  for (int i = 0; i < SWEEP_STEPS; i++) {
    point(lead - (i + 1) * WIDTH, R, x2, y2);
    g.fillTriangle(CX, CY, x1, y1, x2, y2, SWEEP + i);
    x1 = x2, y1 = y2;
  }
  int x, y;
  point(lead, R, x, y);
  g.drawLine(CX, CY, x, y, BEAM);
}

void drawGrid(Canvas& g, int range) {
  g.drawCircle(CX, CY, R, RING);
  g.drawCircle(CX, CY, R / 2, RING);
  g.drawFastHLine(CX - R, CY, 2 * R, RING);
  g.drawFastVLine(CX, CY - R, 2 * R, RING);
  for (int deg = 0; deg < 360; deg += 30) {
    int x1, y1, x2, y2;
    point(deg, R, x1, y1);
    point(deg, R - 5, x2, y2);
    g.drawLine(x1, y1, x2, y2, GREEN);
  }
  g.fillCircle(CX, CY, 2, WHITE);

  g.setTextDatum(lgfx::middle_center);
  g.setTextColor(GREEN, BLACK);
  g.drawString("N", CX, 14, &lgfx::fonts::Font2);
  char text[16];
  if (range % 2) snprintf(text, sizeof(text), "%d.5", range / 2);
  else snprintf(text, sizeof(text), "%d", range / 2);
  g.drawString(text, CX, CY + R / 2, &lgfx::fonts::Font0);
}

// Draws the part of a line inside the outer ring; coordinates are from the centre.
void lineInCircle(Canvas& g, float x0, float y0, float x1, float y1, uint32_t colour) {
  float dx = x1 - x0, dy = y1 - y0;
  float a = dx * dx + dy * dy;
  if (a <= 0) return;
  float b = x0 * dx + y0 * dy, c = x0 * x0 + y0 * y0 - (R - 1) * (R - 1);
  float root = b * b - a * c;
  if (root <= 0) return;  // misses the circle
  root = sqrtf(root);
  float from = std::max(0.0f, (-b - root) / a), to = std::min(1.0f, (-b + root) / a);
  if (from >= to) return;
  g.drawLine(lroundf(CX + x0 + from * dx), lroundf(CY + y0 + from * dy),
             lroundf(CX + x0 + to * dx), lroundf(CY + y0 + to * dy), colour);
}

// Shapes are drawn from triangles in pixels: x to the right wing, y towards the nose.
void drawSymbol(Canvas& g, int cx, int cy, float track, Kind kind, uint32_t colour) {
  if (kind == Kind::Balloon) {
    g.fillCircle(cx, cy - 2, 4, colour);
    g.fillRect(cx - 1, cy + 4, 3, 2, colour);
    return;
  }
  if (track < 0) {
    g.fillCircle(cx, cy, 3, colour);
    return;
  }
  float sine = sinf(track * RAD), cosine = cosf(track * RAD);
  struct P { float x, y; };
  auto px = [&](P p) { return (int)lroundf(cx + p.x * cosine + p.y * sine); };
  auto py = [&](P p) { return (int)lroundf(cy + p.x * sine - p.y * cosine); };
  auto fill = [&](P a, P b, P c) { g.fillTriangle(px(a), py(a), px(b), py(b), px(c), py(c), colour); };
  auto both = [&](P a, P b, P c) {  // and mirrored to the other side
    fill(a, b, c);
    fill({-a.x, a.y}, {-b.x, b.y}, {-c.x, c.y});
  };
  auto line = [&](P a, P b) { g.drawLine(px(a), py(a), px(b), py(b), colour); };

  switch (kind) {
    case Kind::Airliner:
    case Kind::Heavy: {
      float s = kind == Kind::Heavy ? 1.35f : 1;
      both({0, 8 * s}, {1.2f * s, 5 * s}, {0, -7 * s});       // body
      both({0, 3.5f * s}, {7.5f * s, -3 * s}, {0, -0.5f * s});  // swept wings
      both({0, -4.5f * s}, {3 * s, -7.5f * s}, {0, -6.5f * s});  // tail
      break;
    }
    case Kind::Light:
      both({0, 6}, {1, 3}, {0, -6});
      both({0, 3.5f}, {7, 2.5f}, {7, 0.5f});  // straight wings
      both({0, 3.5f}, {7, 0.5f}, {0, 0});
      both({0, -4}, {3, -5.5f}, {0, -6});
      break;
    case Kind::Glider:
      line({0, 5}, {0, -6});
      line({-10, 0}, {0, 1.5f});  // very long, thin wings
      line({10, 0}, {0, 1.5f});
      line({-2, -6}, {2, -6});
      break;
    case Kind::Helicopter:
      g.fillCircle(px({0, 1}), py({0, 1}), 2, colour);
      line({0, 0}, {0, -9});      // tail boom
      line({-2, -9}, {2, -9});
      line({-6, 7}, {6, -5});     // rotor
      line({6, 7}, {-6, -5});
      break;
    case Kind::Fast:
      both({0, 10}, {1.2f, 1}, {0, -5});    // long nose
      both({0, 3}, {5.5f, -5}, {0, -4});    // delta wing
      break;
    default:  // unknown: an arrowhead
      both({0, 7}, {3.9f, -4.6f}, {0, -2});
  }
}

struct Box {
  int16_t x, y, w, h;
  bool overlaps(const Box& o) const {
    return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h;
  }
  bool insideCircle() const {
    for (int cx : {(int)x, x + w})
      for (int cy : {(int)y, y + h})
        if ((cx - CX) * (cx - CX) + (cy - CY) * (cy - CY) > R * R) return false;
    return true;
  }
};

Box box(int x, int y, int w, int h) { return {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h}; }
}  // namespace

int Radar::range() const { return (metric_ ? RANGES_KM : RANGES_NM)[rangeIndex_]; }

float Radar::rangeNm() const { return metric_ ? range() / KM_PER_NM : range(); }

void Radar::paint(const AircraftList& list, uint32_t now) {
  uint32_t elapsed = lastPaintMs_ ? now - lastPaintMs_ : 0;
  lastPaintMs_ = now;
  float lead = sweepDeg(now);
  for (int i = 0; i < list.count; i++) {
    const Aircraft& a = list.items[i];
    if ((int32_t)(now - a.positionMs) > (int32_t)FORGET_MS) continue;
    Relative rel = relativeTo(a, homeLat_, homeLon_, now);
    if (rel.distanceNm() > rangeNm()) continue;
    float behind = lead - rel.bearingDeg();
    if (behind < 0) behind += 360;
    uint32_t passed = behind / 360 * SWEEP_MS;  // ms since the beam was there
    if (passed >= elapsed) continue;

    uint32_t id = aircraftId(a.hex);
    Painted* slot = &painted_[0];
    for (Painted& p : painted_) {
      if (p.id == id) { slot = &p; break; }
      if (slot->id && (!p.id || (int32_t)(p.ms - slot->ms) < 0)) slot = &p;
    }
    *slot = {id, now - passed, rel.eastNm, rel.northNm};
  }
}

int Radar::visible(const AircraftList& list, uint32_t now) {
  int n = 0;
  for (int i = 0; i < list.count; i++) {
    const Aircraft& a = list.items[i];
    if ((int32_t)(now - a.positionMs) > (int32_t)FORGET_MS) continue;
    // The selected and tracked aircraft stay bright and move smoothly.
    bool pinned = !strcmp(a.hex, followedHex_) || (selecting_ && !strcmp(a.hex, selectedHex_));
    // Zoomed out, a busy airport would be one solid blob of parked aircraft.
    if (a.onGround && rangeIndex_ >= HIDE_GROUND_FROM && !pinned) continue;
    Relative rel = relativeTo(a, homeLat_, homeLon_, now);
    float brightness = 1;
    if (phosphor_ && !pinned) {
      uint32_t id = aircraftId(a.hex);
      const Painted* p = nullptr;
      for (const Painted& c : painted_)
        if (c.id == id) { p = &c; break; }
      if (!p || now - p->ms > PAINT_MS) continue;
      rel = {p->eastNm, p->northNm};
      brightness = std::max(FADED, 1 - (1 - FADED) * (now - p->ms) / SWEEP_MS);
    }
    float d = rel.distanceNm();
    if (d > rangeNm()) continue;
    float scale = R / rangeNm();
    blips_[n++] = {&a, d, rel.bearingDeg(), (int)lroundf(CX + rel.eastNm * scale),
                   (int)lroundf(CY - rel.northNm * scale), brightness};
  }
  std::sort(blips_, blips_ + n,
            [](const Blip& a, const Blip& b) { return a.distanceNm < b.distanceNm; });
  return n;
}

int Radar::find(const char* hex, int n) const {
  for (int i = 0; i < n; i++)
    if (!strcmp(blips_[i].aircraft->hex, hex)) return i;
  return -1;
}

const Aircraft* Radar::selectedAircraft(const AircraftList& list) const {
  for (int i = 0; i < list.count && selecting_; i++)
    if (!strcmp(list.items[i].hex, selectedHex_)) return &list.items[i];
  return nullptr;
}

int Radar::fetchNm(const AircraftList& list, uint32_t now) const {
  float need = rangeNm();
  for (int i = 0; i < list.count && followedHex_[0]; i++) {
    if (strcmp(list.items[i].hex, followedHex_)) continue;
    // In steps of 25, so a departing aircraft does not trigger constant requests.
    float d = relativeTo(list.items[i], homeLat_, homeLon_, now).distanceNm();
    need = std::max(need, ceilf((d + 5) / 25) * 25);
  }
  return std::min(248, (int)ceilf(need));
}

void Radar::select(const Blip& b) {
  strncpy(selectedHex_, b.aircraft->hex, sizeof(selectedHex_) - 1);
  selectedHex_[sizeof(selectedHex_) - 1] = 0;
}

void Radar::turn(int clicks, const AircraftList& list, uint32_t now) {
  if (!clicks) return;
  if (!selecting_) {
    rangeIndex_ = std::max(0, std::min(RANGE_COUNT - 1, rangeIndex_ + clicks));
    return;
  }
  int n = visible(list, now);
  if (!n) return;
  int i = find(selectedHex_, n);
  if (i < 0) i = clicks > 0 ? 0 : n - 1;
  else i = ((i + clicks) % n + n) % n;
  select(blips_[i]);
}

void Radar::click(const AircraftList& list, uint32_t now) {
  selecting_ = !selecting_;
  if (!selecting_) return;
  selectedHex_[0] = 0;
  int n = visible(list, now);
  if (n) select(blips_[std::max(0, find(followedHex_, n))]);
}

bool Radar::doubleClick(const AircraftList& list, uint32_t now) {
  if (!selecting_ && !followedHex_[0]) {  // nothing to track yet: choose one first
    click(list, now);
    return false;
  }
  bool start = selecting_ && selectedHex_[0] && strcmp(selectedHex_, followedHex_);
  memset(followedHex_, 0, sizeof(followedHex_));
  if (start) memcpy(followedHex_, selectedHex_, sizeof(followedHex_));
  selecting_ = false;
  tracks_.follow(start ? aircraftId(followedHex_) : 0);
  return start;
}

void Radar::drawTrack(Canvas& g, const Blip* b, const char* hex) {
  const TrackPoint* points;
  int n = tracks_.get(aircraftId(hex), points);
  uint32_t colour = b ? faded(altitudeColour(b->aircraft->altFt), 0.6f) : faded(NO_ALT, 0.7f);
  float scale = R / rangeNm() / 100;
  float x0 = 0, y0 = 0;
  for (int i = 0; i < n; i++) {
    float x = points[i].x * scale, y = -points[i].y * scale;
    if (i) lineInCircle(g, x0, y0, x, y, colour);
    x0 = x, y0 = y;
  }
  if (n && b) lineInCircle(g, x0, y0, b->x - CX, b->y - CY, colour);
}

void Radar::drawPanel(Canvas& g, const Blip* b) {
  // Keep clear of the selected aircraft; the gap between limits stops flicker.
  if (b && b->y > CY + 25) panelOnTop_ = true;
  if (b && b->y < CY - 25) panelOnTop_ = false;
  int edge = panelOnTop_ ? PANEL_HEIGHT : 240 - PANEL_HEIGHT;
  g.fillRect(0, panelOnTop_ ? 0 : edge, 240, PANEL_HEIGHT, BLACK);
  int half = (int)sqrtf(R * R - (edge - CY) * (edge - CY));
  g.drawFastHLine(CX - half, edge, 2 * half, GREEN);
  g.drawCircle(CX, CY, R, RING);

  g.setTextDatum(lgfx::middle_center);
  int dir = panelOnTop_ ? -1 : 1;  // the widest line stays nearest the middle
  if (!b) {
    g.setTextColor(WHITE);
    g.drawString(selectedHex_[0] ? "Out of range" : "No aircraft", CX, edge + dir * 26,
                 &lgfx::fonts::Font2);
    return;
  }

  const Aircraft& a = *b->aircraft;
  char title[24], flight[32], place[24], altitude[16];
  snprintf(title, sizeof(title), "%s%s%s", nameOf(a), a.type[0] ? "  " : "", a.type);
  if (a.altFt == ALT_UNKNOWN) snprintf(altitude, sizeof(altitude), "alt ?");
  else if (a.onGround) snprintf(altitude, sizeof(altitude), "ground");
  else if (metric_) snprintf(altitude, sizeof(altitude), "%d m", (int)lroundf(a.altFt * METRES_PER_FOOT));
  else snprintf(altitude, sizeof(altitude), "%d ft", a.altFt);
  snprintf(flight, sizeof(flight), "%s   %d %s", altitude,
           (int)lroundf(metric_ ? a.speedKt * KM_PER_NM : a.speedKt), metric_ ? "km/h" : "kt");
  snprintf(place, sizeof(place), "%.1f %s  %03d",
           metric_ ? b->distanceNm * KM_PER_NM : b->distanceNm, distanceUnit(),
           (int)lroundf(b->bearingDeg) % 360);

  g.setTextColor(altitudeColour(a.altFt));
  g.drawString(title, CX, edge + dir * 15, &lgfx::fonts::FreeSansBold9pt7b);
  g.setTextColor(WHITE);
  int w = g.drawString(flight, CX, edge + dir * 34, &lgfx::fonts::Font2);
  g.drawString(place, CX, edge + dir * 51, &lgfx::fonts::Font2);

  if (abs(a.climbFpm) >= 200) {
    int x = CX + w / 2 + 9, y = edge + dir * 34, up = a.climbFpm > 0 ? 1 : -1;
    g.fillTriangle(x, y - 5 * up, x - 4, y + 4 * up, x + 4, y + 4 * up, WHITE);
  }
}

// Shows at the edge which way the tracked aircraft is, when it is beyond the range.
void Radar::drawPointer(Canvas& g, const AircraftList& list, uint32_t now) {
  for (int i = 0; i < list.count; i++) {
    const Aircraft& a = list.items[i];
    if (strcmp(a.hex, followedHex_) || (int32_t)(now - a.positionMs) > (int32_t)FORGET_MS) continue;
    float bearing = relativeTo(a, homeLat_, homeLon_, now).bearingDeg();
    int x, y;
    point(bearing, R - 10, x, y);
    drawSymbol(g, x, y, bearing, Kind::Unknown, WHITE);  // arrow
    point(bearing, R - 38, x, y);
    g.setTextDatum(lgfx::middle_center);
    g.setTextColor(WHITE, BLACK);
    g.drawString(nameOf(a), x, y, &lgfx::fonts::Font0);
  }
}

void Radar::draw(Canvas& g, const AircraftList& list, uint32_t now) {
  paint(list, now);
  int n = visible(list, now);
  const Blip* blips = blips_;
  int selected = selecting_ ? find(selectedHex_, n) : -1;
  int followed = followedHex_[0] ? find(followedHex_, n) : -1;

  g.fillScreen(BLACK);
  drawSweep(g, now);
  drawGrid(g, range());
  if (followedHex_[0]) drawTrack(g, followed >= 0 ? &blips[followed] : nullptr, followedHex_);
  if (selected >= 0 && selected != followed) drawTrack(g, &blips[selected], selectedHex_);

  // Labels go nearest first, and only where they cover no aircraft or other label.
  static Box taken[2 * MAX_AIRCRAFT + 3];  // too big for the stack
  int used = 0;
  taken[used++] = {CX - 7, 6, 14, 16};     // N
  taken[used++] = {CX - 34, 206, 68, 20};  // range
  if (status_[0]) taken[used++] = {CX - 34, 28, 68, 14};
  for (int i = 0; i < n; i++) taken[used++] = box(blips[i].x - 7, blips[i].y - 7, 14, 14);

  g.setTextDatum(lgfx::top_left);
  for (int k = -1; k < n && !selecting_; k++) {
    if (k == followed) continue;  // done first, so it always gets its label
    int i = k < 0 ? followed : k;
    const char* name = nameOf(*blips[i].aircraft);
    int w = strlen(name) * 6, x = blips[i].x, y = blips[i].y;
    const Box spots[] = {box(x + 11, y - 4, w, 8), box(x - 11 - w, y - 4, w, 8),
                         box(x - w / 2, y + 11, w, 8), box(x - w / 2, y - 19, w, 8)};
    for (const Box& s : spots) {
      bool free = s.insideCircle();
      for (int t = 0; t < used && free; t++) free = !s.overlaps(taken[t]);
      if (!free) continue;
      g.setTextColor(faded(altitudeColour(blips[i].aircraft->altFt), blips[i].brightness));
      g.drawString(name, s.x, s.y, &lgfx::fonts::Font0);
      taken[used++] = s;
      break;
    }
  }

  if (!selecting_) {
    char text[16];
    snprintf(text, sizeof(text), "%d %s", range(), distanceUnit());
    g.setTextDatum(lgfx::middle_center);
    g.setTextColor(WHITE, BLACK);
    g.drawString(text, CX, 216, &lgfx::fonts::Font2);
  }

  // Farthest first, so the nearest aircraft ends up on top.
  for (int i = n - 1; i >= 0; i--)
    drawSymbol(g, blips[i].x, blips[i].y, blips[i].aircraft->trackDeg, blips[i].aircraft->kind,
               faded(altitudeColour(blips[i].aircraft->altFt), blips[i].brightness));
  if (followed >= 0) g.drawCircle(blips[followed].x, blips[followed].y, 12, WHITE);
  if (followedHex_[0] && followed < 0) drawPointer(g, list, now);

  if (status_[0] && !(selecting_ && panelOnTop_)) {
    g.setTextDatum(lgfx::middle_center);
    g.setTextColor(WARNING, BLACK);
    g.drawString(status_, CX, 35, &lgfx::fonts::Font2);
  }

  if (selecting_) {
    drawPanel(g, selected >= 0 ? &blips[selected] : nullptr);
    if (selected >= 0) {
      const Blip& b = blips[selected];
      drawSymbol(g, b.x, b.y, b.aircraft->trackDeg, b.aircraft->kind, altitudeColour(b.aircraft->altFt));
      g.drawCircle(b.x, b.y, 12, WHITE);
      g.drawCircle(b.x, b.y, 13, WHITE);
    }
  }
}
