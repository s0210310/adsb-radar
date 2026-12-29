#pragma once
#include "aircraft.h"
#include "outline.h"
#include "tracks.h"

namespace lgfx { inline namespace v1 { class LGFX_Sprite; } }

// Radar screen: what the knob does, and drawing. No hardware access here, so
// tools/preview can run the same code on a computer.
class Radar {
 public:
  void setHome(float lat, float lon) { homeLat_ = lat, homeLon_ = lon; }
  // Short warning shown on the radar, "" for none. Must be a string constant.
  void setStatus(const char* text) { status_ = text; }

  void turn(int clicks, const AircraftList& list, uint32_t nowMs);
  void click(const AircraftList& list, uint32_t nowMs);
  // Tracks the selected aircraft, or stops tracking. True if tracking just started.
  bool doubleClick(const AircraftList& list, uint32_t nowMs);
  void newPositions(const AircraftList& list) { tracks_.update(list, homeLat_, homeLon_); }
  void addHistory(const History& h) { tracks_.prepend(h); }
  void draw(lgfx::v1::LGFX_Sprite& g, const AircraftList& list, uint32_t nowMs);

  void setMetric(bool metric) { metric_ = metric; }
  // Phosphor: aircraft light up where the sweep passes them, then fade.
  void setPhosphor(bool on) { phosphor_ = on; }
  // Country borders and coastlines; needs a map.
  void setMap(const uint8_t* data, size_t size) { outline_.setMap(data, size); }
  void setOutlines(bool on) { outlines_ = on; }
  int outlinePoints() const { return outline_.size(); }
  int range() const;       // in the units on screen: nm or km
  float rangeNm() const;
  int fetchNm(const AircraftList& list, uint32_t nowMs) const;  // reaches the tracked one
  const char* distanceUnit() const { return metric_ ? "km" : "nm"; }
  bool selecting() const { return selecting_; }
  const Aircraft* selectedAircraft(const AircraftList& list) const;  // null if none
  const char* selectedHex() const { return selectedHex_; }
  const char* followedHex() const { return followedHex_; }  // "" if none
  bool trackStart(const char* hex, uint32_t& ms) const { return tracks_.startOf(aircraftId(hex), ms); }

 private:
  struct Blip {
    const Aircraft* aircraft;
    float distanceNm, bearingDeg;
    int x, y;
    float brightness;
  };
  // Aircraft inside the current range, nearest first.
  int visible(const AircraftList& list, uint32_t nowMs);  // fills blips_
  int find(const char* hex, int n) const;                 // index in blips_, or -1
  void select(const Blip& b);
  // Lights up every aircraft the beam has passed since the last frame.
  void paint(const AircraftList& list, uint32_t nowMs);
  void drawTrack(lgfx::v1::LGFX_Sprite& g, const Blip* b, const char* hex);
  void drawPointer(lgfx::v1::LGFX_Sprite& g, const AircraftList& list, uint32_t nowMs);
  void drawPanel(lgfx::v1::LGFX_Sprite& g, const Blip* selected);

  float homeLat_ = 0, homeLon_ = 0;
  const char* status_ = "";
  int rangeIndex_ = 2;
  bool metric_ = false;
  bool selecting_ = false;
  bool panelOnTop_ = false;
  char selectedHex_[8] = "";
  char followedHex_[8] = "";
  bool phosphor_ = false;
  bool outlines_ = true;

  struct Painted {
    uint32_t id, ms;
    float eastNm, northNm;
  };
  Painted painted_[MAX_AIRCRAFT] = {};
  uint32_t lastPaintMs_ = 0;
  Blip blips_[MAX_AIRCRAFT];  // scratch, too big for the stack
  Tracks tracks_;
  Outline outline_;
};
