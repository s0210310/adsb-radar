#include "feed_parser.h"
#include <ArduinoJson.h>
#include <string.h>

void FeedParser::begin(AircraftList* out, float homeLat, float homeLon, uint32_t receivedMs) {
  out_ = out;
  out_->count = 0;
  homeLat_ = homeLat;
  homeLon_ = homeLon;
  receivedMs_ = receivedMs;
  depth_ = 0;
  inString_ = escaped_ = sawArray_ = capturing_ = false;
  length_ = 0;
}

void FeedParser::write(const char* data, size_t n) {
  for (size_t i = 0; i < n; i++) {
    char c = data[i];
    bool finished = false;
    if (inString_) {
      if (escaped_) escaped_ = false;
      else if (c == '\\') escaped_ = true;
      else if (c == '"') inString_ = false;
    } else if (c == '"') {
      inString_ = true;
    } else if (c == '{' || c == '[') {
      depth_++;
      if (c == '[' && depth_ == 2) sawArray_ = true;
      if (c == '{' && depth_ == 3) {  // document { array [ aircraft {
        capturing_ = true;
        length_ = 0;
      }
    } else if (c == '}' || c == ']') {
      finished = capturing_ && depth_ == 3;
      depth_--;
    }
    if (capturing_) {
      // One past the end marks an object too long to be real; it is skipped.
      if (length_ < sizeof(object_)) object_[length_] = c;
      if (length_ <= sizeof(object_)) length_++;
    }
    if (finished) {
      capturing_ = false;
      if (length_ <= sizeof(object_)) parseObject();
    }
  }
}

// ADS-B emitter category to shape.
static Kind kindOf(const char* category) {
  if (category[0] == 'A') switch (category[1]) {
    case '1': return Kind::Light;
    case '2': case '3': case '4': return Kind::Airliner;
    case '5': return Kind::Heavy;
    case '6': return Kind::Fast;
    case '7': return Kind::Helicopter;
  }
  if (category[0] == 'B') switch (category[1]) {
    case '1': return Kind::Glider;
    case '2': return Kind::Balloon;
    case '4': return Kind::Light;  // ultralight, paraglider
  }
  return Kind::Unknown;
}

static void copyTrimmed(char* to, size_t size, const char* from) {
  size_t n = 0;
  while (from && from[n] && n < size - 1) {
    to[n] = from[n];
    n++;
  }
  while (n && to[n - 1] == ' ') n--;
  to[n] = 0;
}

void FeedParser::parseObject() {
  JsonDocument doc;
  if (deserializeJson(doc, object_, length_)) return;
  if (!doc["lat"].is<float>() || !doc["lon"].is<float>()) return;
  const char* category = doc["category"] | "";
  if (category[0] == 'C') return;  // airport vehicles and fixed obstacles

  Aircraft a{};
  copyTrimmed(a.hex, sizeof(a.hex), doc["hex"] | "");
  if (!a.hex[0]) return;
  copyTrimmed(a.callsign, sizeof(a.callsign), doc["flight"] | "");
  copyTrimmed(a.type, sizeof(a.type), doc["t"] | "");
  copyTrimmed(a.registration, sizeof(a.registration), doc["r"] | "");
  a.kind = kindOf(category);
  a.lat = doc["lat"];
  a.lon = doc["lon"];
  a.onGround = !strcmp(doc["alt_baro"] | "", "ground");
  if (a.onGround) a.altFt = 0;
  else a.altFt = doc["alt_baro"] | (doc["alt_geom"] | ALT_UNKNOWN);
  a.speedKt = doc["gs"] | 0.0f;
  a.trackDeg = doc["track"] | (doc["true_heading"] | TRACK_UNKNOWN);
  a.climbFpm = (int)(doc["baro_rate"] | (doc["geom_rate"] | 0.0f));
  float age = doc["seen_pos"] | 0.0f;
  if (age < 0 || age > 3600) return;
  a.positionMs = receivedMs_ - (uint32_t)(age * 1000);
  add(a);
}

// When the list is full, the farthest aircraft makes way for a nearer one.
void FeedParser::add(const Aircraft& a) {
  if (out_->count < MAX_AIRCRAFT) {
    out_->items[out_->count++] = a;
    return;
  }
  auto distance = [&](const Aircraft& x) {
    return relativeTo(x, homeLat_, homeLon_, x.positionMs).distanceNm();
  };
  int farthest = 0;
  float most = -1;
  for (int i = 0; i < out_->count; i++) {
    float d = distance(out_->items[i]);
    if (d > most) most = d, farthest = i;
  }
  if (distance(a) < most) out_->items[farthest] = a;
}
