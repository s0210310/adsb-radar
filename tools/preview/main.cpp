// Runs the radar on a computer: checks its behaviour and writes PNG screenshots.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "../../src/config.h"
#include "../../src/button.h"
#include "../../src/feed_parser.h"
#include "../../src/palette.h"
#include "../../src/photo.h"
#include "../../src/radar.h"
#include "../../src/screens.h"
#include "../../src/settings.h"
#include "../../src/simulator.h"
#include "../../src/trace.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static std::string outDir;
static void save(lgfx::LGFX_Sprite& s, const char* name) {
  size_t len = 0;
  void* png = s.createPng(&len, 0, 0, 240, 240);
  CHECK(png && len);
  if (!png) return;
  FILE* f = fopen((outDir + "/" + name + ".png").c_str(), "wb");
  CHECK(f != nullptr);
  if (f) { fwrite(png, 1, len, f); fclose(f); }
  free(png);
}

static std::string slurp(const char* path) {
  std::string s;
  FILE* f = fopen(path, "rb");
  CHECK(f != nullptr);
  if (!f) return s;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f))) s.append(buf, n);
  fclose(f);
  return s;
}

static FeedParser parser;
static bool parse(const std::string& text, AircraftList& out, size_t chunk = 1000) {
  parser.begin(&out, HOME_LAT, HOME_LON, 100000);
  for (size_t i = 0; i < text.size(); i += chunk)
    parser.write(text.data() + i, std::min(chunk, text.size() - i));
  return parser.complete();
}

static void testParser(lgfx::LGFX_Sprite& g) {
  // Invented aircraft in the format of the real responses, see make_samples.py
  static AircraftList a, b;
  std::string real = slurp("sample-ac.json");
  CHECK(parse(real, a));
  CHECK(a.count == 88);
  int ground = 0;
  for (int i = 0; i < a.count; i++) ground += a.items[i].onGround;
  CHECK(ground == 12);
  CHECK(!strcmp(a.items[0].hex, "f00001") && !strcmp(a.items[0].callsign, "TEST1"));
  CHECK(!strcmp(a.items[0].type, "BCS3") && a.items[0].altFt == 30000);
  CHECK(fabsf(a.items[0].lat - 51.234567f) < 1e-5f && fabsf(a.items[0].speedKt - 441.5f) < 0.01f);
  CHECK(a.items[0].climbFpm == 1152 && a.items[0].positionMs == 100000);
  CHECK(a.items[0].kind == Kind::Airliner && a.items[1].kind == Kind::Helicopter);
  CHECK(!strcmp(a.items[0].registration, "X-T001"));
  CHECK(a.items[1].altFt == -125 && !a.items[1].onGround);
  CHECK(a.items[1].positionMs == 100000 - 40500);
  for (size_t chunk : {1, 7, 4096, 100000}) {  // the network may split anywhere
    CHECK(parse(real, b, chunk));
    CHECK(b.count == a.count && !memcmp(b.items, a.items, sizeof(Aircraft) * a.count));
  }
  CHECK(parse(slurp("sample-aircraft.json"), b) && b.count == 6);

  CHECK(!parse(real.substr(0, real.size() / 2), b));  // connection dropped
  CHECK(!parse("", b));
  CHECK(!parse("<html>429</html>", b));
  CHECK(!parse("{\"message\":\"no key\"}", b));
  CHECK(parse("{\"ac\":[],\"now\":1}", b) && b.count == 0);
  CHECK(parse(R"({"ac":[{"hex":"a","flight":"}]\"{","lat":1,"lon":2,"x":[{"y":1}]},{"hex":"b"},{"hex":"c","lat":null,"lon":2}]})", b));
  CHECK(b.count == 1 && !strcmp(b.items[0].callsign, "}]\"{"));
  CHECK(b.items[0].trackDeg == TRACK_UNKNOWN && b.items[0].altFt == ALT_UNKNOWN);
  CHECK(parse("{\"ac\":[{\"hex\":\"a\",\"lat\":1,\"lon\":2,\"z\":\"" + std::string(5000, 'z') +
              "\"},{\"hex\":\"b\",\"lat\":1,\"lon\":2}]}", b));
  CHECK(b.count == 1 && !strcmp(b.items[0].hex, "b"));  // oversized one skipped

  // More than fit: the nearest must survive, wherever they are in the response
  std::string many = "{\"ac\":[";
  for (int i = 0; i < 300; i++) {
    char o[96];
    snprintf(o, sizeof(o), "%s{\"hex\":\"%06d\",\"lat\":%f,\"lon\":%f}", i ? "," : "", i,
             HOME_LAT + (300 - i) * 0.005, HOME_LON);
    many += o;
  }
  CHECK(parse(many + "]}", b) && b.count == MAX_AIRCRAFT);
  for (int i = 0; i < b.count; i++) CHECK(atoi(b.items[i].hex) >= 300 - MAX_AIRCRAFT);

  Radar radar;
  radar.setHome(HOME_LAT, HOME_LON);
  for (int range : {25, 50, 100}) {
    radar.draw(g, a, 101000);
    save(g, ("real-" + std::to_string(range)).c_str());
    radar.turn(1, a, 101000);
  }
  radar.setStatus("No data");
  radar.draw(g, a, 130000);
  save(g, "real-stale");
  radar.click(b, 100000 + 61000);
  CHECK(!radar.selectedHex()[0]);  // everything is too old by now
}

static void testSettings() {
  float lat, lon;
  CHECK(parseLocation("50.9014, 4.4844", lat, lon) && fabsf(lat - 50.9014f) < 1e-4f);
  CHECK(parseLocation(" (-33.9,151.2) ", lat, lon) && lat < 0 && lon > 151);
  CHECK(parseLocation("50.9 4.4", lat, lon));
  for (const char* bad : {"", "50.9", "abc", "91, 4", "50, 181", "50,9014, 4,4844", "50.9, 4.4 x", "nan, 1", ","})
    CHECK(!parseLocation(bad, lat, lon));
  char url[64];
  CHECK(buildFeedUrl(url, sizeof(url), "http://x/{lat}/{lon}/{dist}", -33.9461f, 151.177f, 27));
  CHECK(!strcmp(url, "http://x/-33.95/151.18/27"));
  CHECK(!buildFeedUrl(url, 10, "http://x/{lat}", 1, 1, 1));
  CHECK(validFeedUrl("http://pi.local/data/aircraft.json") && validFeedUrl("https://a/{lat}"));
  CHECK(!validFeedUrl("ftp://a") && !validFeedUrl("http://a b") && !validFeedUrl(""));
}

// Plays "down/up" times through the button and returns what it reported.
static std::string presses(std::initializer_list<int> edges) {
  Button b;
  std::string out;
  for (int t = 0; t < 4000; t++) {
    bool down = false;
    for (int e : edges) if (t >= e) down = !down;
    Button::Press p = b.update(down, 0xFFFFFF00u + t);  // also across the millis() wrap
    if (p == Button::Press::Short) out += 'S';
    if (p == Button::Press::Double) out += 'D';
    if (p == Button::Press::Long) out += 'L';
  }
  return out;
}

static void testButton() {
  CHECK(presses({100, 200}) == "S");
  CHECK(presses({100, 200, 350, 450}) == "D");
  CHECK(presses({100, 200, 900, 1000}) == "SS");
  CHECK(presses({100, 200, 350, 450, 600, 700}) == "DS");
  CHECK(presses({100, 1500}) == "L");
  CHECK(presses({100, 200, 350, 1500}) == "L");
  CHECK(presses({100, 105}) == "");                                  // glitch
  CHECK(presses({100, 104, 108, 200, 204, 208}) == "S");             // bouncing contact
  CHECK(presses({100, 200, 495, 595}) == "D");                       // just in time
}

// Distance from a position to the nearest part of a course, in 1/100 nm.
static float offLine(TrackPoint p, const TrackPoint* line, int n) {
  float best = 1e9;
  for (int i = 1; i < n; i++) {
    float dx = line[i].x - line[i - 1].x, dy = line[i].y - line[i - 1].y;
    float px = p.x - line[i - 1].x, py = p.y - line[i - 1].y;
    float t = std::max(0.0f, std::min(1.0f, (px * dx + py * dy) / (dx * dx + dy * dy)));
    best = std::min(best, hypotf(px - t * dx, py - t * dy));
  }
  return best;
}

static void testTracks() {
  TrackPoint p[8];
  int n = 0;
  Cone cone;
  for (int i = 0; i < 100; i++) appendPoint(p, n, 8, cone, {(int16_t)(i * 50), (int16_t)(i * 20)});
  CHECK(n == 2 && p[1].x == 4950);                                   // straight: two points
  appendPoint(p, n, 8, cone, p[1]);
  CHECK(n == 2);                                                     // standing still
  appendPoint(p, n, 8, cone, {4950, 3000});
  CHECK(n == 3);                                                     // a turn is kept
  for (int i = 0; i < 50; i++) {
    appendPoint(p, n, 8, cone, {(int16_t)(i * 100), (int16_t)(i % 2 * 500)});
    CHECK(n >= 2 && n <= 8);
  }
  CHECK(p[n - 1].x == 4900);                                         // full: newest survive

  // Whatever the shape, no position may end up away from the drawn line
  for (int shape = 0; shape < 4; shape++) {
    TrackPoint raw[300], kept[400];
    int count = 0;
    Cone c;
    for (int i = 0; i < 300; i++) {
      float a = i * (shape == 0 ? 0.002f : shape == 1 ? 0.02f : 0.2f);
      float size = shape == 0 ? 20000 : shape == 1 ? 4000 : 300;
      raw[i] = toTrackPoint(size / 100 * sinf(a) + (shape == 3 ? i * 0.3f : 0), size / 100 * cosf(a));
      appendPoint(kept, count, 400, c, raw[i]);
    }
    float worst = 0;
    for (const TrackPoint& r : raw) worst = std::max(worst, offLine(r, kept, count));
    printf("course shape %d: 300 positions kept as %d points, at most %.3f nm off\n", shape, count, worst / 100);
    CHECK(worst <= 5);
  }

  // More aircraft than slots, over time
  static Tracks t;
  static AircraftList list;
  for (int round = 0; round < 4; round++) {
    list.count = 90;
    for (int i = 0; i < list.count; i++) {
      Aircraft& a = list.items[i];
      a = {};
      snprintf(a.hex, sizeof(a.hex), "%06d", round * 100 + i);
      a.lat = HOME_LAT + 0.1f; a.lon = HOME_LON; a.positionMs = round * 1000;
    }
    t.update(list, HOME_LAT, HOME_LON);
  }
  const TrackPoint* q;
  for (int i = 300; i < 390; i++) CHECK(t.get(aircraftId(std::to_string(1000000 + i).substr(1).c_str()), q) == 1);
  CHECK(t.get(aircraftId("000000"), q) == 0);
}

static void testTrace(lgfx::LGFX_Sprite& g) {
  CHECK(parseHttpDate("Sun, 27 Dec 2026 00:12:33 GMT") == 1798330353.0);
  CHECK(parseHttpDate("Tue, 29 Feb 2028 23:59:59 GMT") == 1835481599.0);
  CHECK(parseHttpDate("nonsense") == 0);
  std::string gz = slurp("sample-trace.json.gz");
  const uint8_t* d = (const uint8_t*)gz.data();
  char* text = gunzip(d, gz.size(), 48 * 1024);
  CHECK(text && strlen(text) == 14092);
  if (!text) return;
  static History h, half;
  CHECK(parseTrace(text, 2e9, HOME_LAT, HOME_LON, h) && h.count >= 5 && h.count <= 92);
  CHECK(parseTrace(text, 1800000000.15 + 400, HOME_LAT, HOME_LON, half) && half.count < h.count);
  CHECK(parseTrace(text, 0, HOME_LAT, HOME_LON, half) && half.count == 0);
  Aircraft a{};  // last point of the file
  a.lat = 50.972666f; a.lon = 3.513473f;
  Relative r = relativeTo(a, HOME_LAT, HOME_LON, 0);
  TrackPoint last = toTrackPoint(r.eastNm, r.northNm);
  CHECK(abs(last.x - h.points[h.count - 1].x) <= 3 && abs(last.y - h.points[h.count - 1].y) <= 3);
  int checked = 0;
  for (const char* q = strstr(text, "\"trace\""); (q = strchr(q + 1, '[')); ) {
    double s0;
    if (sscanf(q, "[%lf,%f,%f", &s0, &a.lat, &a.lon) != 3) continue;
    Relative w = relativeTo(a, HOME_LAT, HOME_LON, 0);
    CHECK(offLine(toTrackPoint(w.eastNm, w.northNm), h.points, h.count) <= 5);
    checked++;
  }
  CHECK(checked == 92);
  printf("trace: 92 positions kept as %d points\n", h.count);
  text[9000] = 0;
  CHECK(!parseTrace(text, 2e9, HOME_LAT, HOME_LON, half));            // cut short
  free(text);
  CHECK(parseTrace(R"({"timestamp":100,"trace":[[0,51,4,1,1,1,0,1],[9,51.5,4,1,1,1,2,1,{"a":[1,2]}],[19,51.6,4.5,"ground",null,1,0]]})", 2e9, HOME_LAT, HOME_LON, half));
  CHECK(half.count == 2);                                            // new flight drops the old
  CHECK(!parseTrace("{}", 2e9, 0, 0, half));

  CHECK(!gunzip(d, gz.size(), 1000));                                // too big
  CHECK(!gunzip(d, gz.size() / 2, 48 * 1024));
  CHECK(!gunzip(d, 5, 48 * 1024));
  for (size_t i = 0; i < gz.size(); i += 7) {                        // damaged: no crash
    std::string bad = gz;
    bad[i] ^= 0x55;
    char* out = gunzip((const uint8_t*)bad.data(), bad.size(), 48 * 1024);
    if (out) parseTrace(out, 2e9, HOME_LAT, HOME_LON, half);
    free(out);
  }
}

static bool lit(lgfx::LGFX_Sprite& g, int x, int y) {  // any aircraft colour nearby
  for (int dx = -3; dx <= 3; dx++)
    for (int dy = -3; dy <= 3; dy++) {
      uint32_t c = g.readPixelRGB(x + dx, y + dy).get();
      if ((c >> 16 & 255) > 40) return true;                         // sweep and grid have no red
    }
  return false;
}

static void testPhosphor(lgfx::LGFX_Sprite& g) {
  static Radar radar;
  static AircraftList list;
  radar.setHome(HOME_LAT, HOME_LON);
  radar.setPhosphor(true);
  // Standing still, due east 12.5 nm (178,120) and due west 40 nm, high up (pink)
  list.count = 2;
  for (int i = 0; i < 2; i++) {
    Aircraft& a = list.items[i];
    a = {};
    strcpy(a.hex, i ? "WEST" : "EAST");
    a.lat = HOME_LAT; a.altFt = 30000;
    a.lon = HOME_LON + (i ? -40 : 12.5f) / (60 * cosf(HOME_LAT * 0.01745329f));
  }
  auto run = [&](uint32_t from, uint32_t to) {
    for (uint32_t t = from; t < to; t += 16) {
      list.items[0].positionMs = list.items[1].positionMs = t;
      radar.draw(g, list, t);
    }
  };
  run(8000, 8950);
  CHECK(!lit(g, 178, 120));                                          // beam not there yet
  run(8950, 9100);
  CHECK(lit(g, 178, 120));                                           // just passed
  uint32_t bright = g.readPixelRGB(178, 120).get();
  run(9100, 12900);
  uint32_t faded = g.readPixelRGB(178, 120).get();
  CHECK(lit(g, 178, 120) && (faded >> 16 & 255) < (bright >> 16 & 255) / 2);
  run(12900, 13100);
  CHECK(g.readPixelRGB(178, 120).get() == bright);                   // refreshed
  radar.turn(1, list, 13100);                                        // zoom out to 50 nm
  run(13100, 14900);
  CHECK(lit(g, 149, 120));                                           // known one stays
  CHECK(!lit(g, 27, 120));                                           // new one waits (beam at 171 deg)
  run(14900, 15100);
  CHECK(lit(g, 27, 120));
  radar.setPhosphor(false);
  radar.draw(g, list, 15200);
  CHECK(lit(g, 27, 120) && lit(g, 149, 120));

  // The fade must be smooth: many small steps, never brighter, on every colour channel
  radar.setPhosphor(true);
  radar.turn(-1, list, 15200);
  run(15200, 17100);  // the beam passes 90 degrees at 17000
  int changes = 0, biggest = 0;
  auto sum = [&] { uint32_t c = g.readPixelRGB(178, 120).get(); return (int)((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)); };
  int before = sum(), start = before;
  for (uint32_t t = 17100; t < 20950; t += 16) {
    run(t, t + 1);
    int now = sum();
    CHECK(now <= before);
    changes += now != before;
    biggest = std::max(biggest, before - now);
    before = now;
  }
  printf("fade: %d steps, largest %d of %d\n", changes, biggest, start);
  CHECK(changes >= 40 && biggest <= start / 40);

  // Real traffic after a full turn
  static AircraftList real;
  parse(slurp("sample-ac.json"), real);
  static Radar r2;
  r2.setHome(HOME_LAT, HOME_LON);
  r2.setPhosphor(true);
  r2.turn(1, real, 100000);
  for (uint32_t t = 100000; t < 105500; t += 16) r2.draw(g, real, t);
  save(g, "phosphor");
}

static void testFollow(lgfx::LGFX_Sprite& g) {
  static Radar radar;
  static AircraftList list;
  radar.setHome(HOME_LAT, HOME_LON);
  uint32_t t = 0;
  simulator::begin(0);
  auto fly = [&](uint32_t ms) {
    for (uint32_t end = t + ms; t < end; t += 5000) {
      simulator::snapshot(list, t);
      radar.newPositions(list);
      radar.draw(g, list, t);
    }
  };
  fly(240000);
  CHECK(!radar.doubleClick(list, t) && radar.selecting());           // nothing chosen: selects
  while (strcmp(radar.selectedHex(), "SIM011")) radar.turn(1, list, t);
  radar.draw(g, list, t);
  save(g, "course-selected");
  CHECK(radar.doubleClick(list, t) && !radar.selecting());
  CHECK(!strcmp(radar.followedHex(), "SIM011"));
  fly(120000);
  radar.draw(g, list, t);
  save(g, "course-tracked");
  radar.turn(-2, list, t);
  radar.draw(g, list, t);
  save(g, "course-close");
  radar.turn(2, list, t);
  radar.click(list, t);
  CHECK(!strcmp(radar.selectedHex(), "SIM011"));                     // starts at the tracked one
  CHECK(!radar.doubleClick(list, t) && !radar.followedHex()[0]);     // same again: stop

  // A fast one that leaves the range keeps being fetched, and is pointed at
  radar.click(list, t);
  while (strcmp(radar.selectedHex(), "SIM002")) radar.turn(1, list, t);
  CHECK(radar.doubleClick(list, t));
  History h;
  Cone cone;
  strcpy(h.hex, "SIM002");
  for (int i = 0; i < 20; i++) appendPoint(h.points, h.count, 200, cone, {(int16_t)(3000 - i * 80), (int16_t)(1800 + i * i * -3)});
  radar.addHistory(h);
  radar.draw(g, list, t);
  save(g, "course-history");
  radar.turn(-2, list, t);
  fly(60000);
  radar.draw(g, list, t);
  save(g, "course-away");
  int fetch = radar.fetchNm(list, t);
  CHECK(radar.range() == 5 && fetch >= 25 && fetch % 25 == 0);
  CHECK(!radar.doubleClick(list, t) && !radar.followedHex()[0]);
  CHECK(radar.fetchNm(list, t) == 5);
}

static bool collect(const std::string& in, size_t chunk, JpegCollector& j) {
  for (size_t i = 0; i < in.size(); i += chunk)
    if (!j.write((const uint8_t*)in.data() + i, std::min(chunk, in.size() - i))) return false;
  return j.complete();
}

// Draws a photo the way the radar does, on a 16-bit canvas standing in for the display.
static bool showPhoto(const std::string& jpeg, lgfx::LGFX_Sprite& g, const char* name) {
  JpegCollector j;
  if (!collect(jpeg, 1000, j)) return false;
  static uint8_t pixels[240 * 240 * 2];
  lgfx::LGFX_Sprite tft;
  tft.setColorDepth(16);
  tft.setBuffer(pixels, 240, 240, 16);
  screens::photoFrame(g, "G-TEST  A320", "Test Photographer");
  g.pushSprite(&tft, 0, 0);
  float scale = std::min(240.0f / j.width(), (float)screens::PHOTO_HEIGHT / j.height());
  int w = j.width() * scale, h = j.height() * scale;
  size_t size = j.size();
  uint8_t* data = j.release();
  bool ok = tft.drawJpg(data, size, 120 - w / 2, screens::PHOTO_TOP + (screens::PHOTO_HEIGHT - h) / 2, w, h, 0, 0, scale, scale);
  free(data);
  save(tft, name);
  return ok;
}

static void testPhoto(lgfx::LGFX_Sprite& g) {
  std::string jpg = slurp("sample-photo.jpg");
  CHECK(jpg.size() > 18000);
  std::string first;
  for (size_t chunk : {1, 7, 1024, 100000}) {
    JpegCollector j;
    CHECK(collect(jpg, chunk, j) && j.width() == 150 && j.height() == 100 && j.size() < 6000);
    size_t n = j.size();
    uint8_t* d = j.release();
    std::string out((char*)d, n);
    free(d);
    if (first.empty()) first = out;
    CHECK(out == first);
  }
  CHECK(showPhoto(jpg, g, "photo"));
  JpegCollector a, b, c, e;
  CHECK(!collect(slurp("sample-progressive.jpg"), 1000, a));
  CHECK(!collect(jpg.substr(0, jpg.size() - 200), 1000, b));
  CHECK(!collect("<html>not a picture</html>", 1000, c));
  CHECK(!collect(jpg.substr(0, jpg.size() - 2) + std::string(20000, 'z'), 1000, e));  // too big
  for (size_t i = 0; i < first.size(); i += 5) {  // damaged: no crash
    std::string bad = first;
    bad[i] ^= 0x3C;
    showPhoto(bad, g, "photo-damaged");
  }

  char url[160], credit[36];
  auto reply = [&](const char* t) { return parsePhotoReply(t, url, sizeof(url), credit, sizeof(credit)); };
  CHECK(reply(R"({"status":200,"count":1,"data":[{"image":"https://airport-data.com/images/1.jpg","link":"x","photographer":"Jos\u00e9 M\u00fcller"}]})"));
  CHECK(!strcmp(url, "https://airport-data.com/images/1.jpg") && !strcmp(credit, "Jose Muller"));
  CHECK(!reply(R"({"status":404,"error":"Aircraft thumbnail not found."})"));
  CHECK(!reply(R"({"data":[{"image":"https://airport-data.com.evil.example/1.jpg"}]})"));
  CHECK(!reply(R"({"data":[{"image":"http://192.168.1.1/"}]})"));
  CHECK(!reply(R"({"data":[]})") && !reply("") && !reply("<html>"));
  CHECK(!reply(("{\"data\":[{\"image\":\"https://airport-data.com/" + std::string(300, 'a') + "\"}]}").c_str()));
  char tiny[4];
  toAscii("\xE4\xB8\xAD ok long", tiny, sizeof(tiny));
  CHECK(!strcmp(tiny, "? o"));
  toAscii("\xC3", tiny, sizeof(tiny));  // cut in the middle of a character
  CHECK(validRegistration("G-ABCD") && validRegistration("N123AB"));
  CHECK(!validRegistration("") && !validRegistration("A&n=9") && !validRegistration("~123456"));
}

// All shapes in four directions, at real size.
static void testShapes(lgfx::LGFX_Sprite& g) {
  static AircraftList list;
  static Radar radar;
  radar.setHome(HOME_LAT, HOME_LON);
  const char* names[] = {"unknown", "light", "airliner", "heavy", "fast", "heli", "glider", "balloon"};
  list.count = 0;
  for (int k = 0; k < 8; k++)
    for (int d = 0; d < 4; d++) {
      Aircraft& a = list.items[list.count++];
      a = {};
      snprintf(a.hex, sizeof(a.hex), "%d%d", k, d);
      if (!d) strcpy(a.callsign, names[k]); else strcpy(a.callsign, " ");
      a.kind = (Kind)k;
      a.trackDeg = d * 100;
      a.altFt = k * 5000;
      a.positionMs = 1000;
      a.lat = HOME_LAT + (15 - k * 4.4f) / 60;
      a.lon = HOME_LON + (-7 + d * 6.5f) / (60 * cosf(HOME_LAT * 0.01745329f));
    }
  radar.draw(g, list, 1000);
  save(g, "shapes");
}

// The ESP32 draws in two halves through one small buffer. Any drawing call that ignores
// the clip rectangle would write outside it; the address sanitizer catches that here.
template <typename F>
static void testHalves(lgfx::LGFX_Sprite& whole, F draw) {
  draw(whole);
  uint8_t* buffer = (uint8_t*)malloc(240 * 120);
  lgfx::LGFX_Sprite half;
  palette::begin(half);
  int wrong = 0;
  for (int h = 0; h < 2; h++) {
    half.setBuffer(buffer - h * 120 * 240, 240, 240, 8);
    half.setClipRect(0, h * 120, 240, 120);
    draw(half);
    wrong += !!memcmp(buffer, (uint8_t*)whole.getBuffer() + h * 120 * 240, 240 * 120);
  }
  CHECK(wrong == 0);
  free(buffer);
}

// Country outlines, against the real map file
static void testOutline(lgfx::LGFX_Sprite& g) {
  static std::string map = slurp("../../assets/map.bin");
  auto data = [](const std::string& s) { return (const uint8_t*)s.data(); };
  static Outline o;
  o.setMap(data(map), map.size());

  // Nearest line of a kind to a place, in km, seen from a radar at that place
  auto distance = [&](float lat, float lon, bool coast) {
    o.prepare(lat, lon, 25, 115);
    float best = 1e9;
    o.each([&](int x0, int y0, int x1, int y1, bool c) {
      if (c != coast) return;
      float dx = x1 - x0, dy = y1 - y0;
      float t = std::max(0.0f, std::min(1.0f, -(x0 * dx + y0 * dy) / (dx * dx + dy * dy)));
      best = std::min(best, hypotf(x0 + t * dx, y0 + t * dy));
    });
    return best * 25 * 1.852f / 115;
  };
  CHECK(distance(50.7547f, 6.0208f, false) < 2.5f);    // where BE, NL and DE meet; the source is 1.8 off
  CHECK(distance(51.2350f, 2.9130f, true) < 2);        // Ostend
  CHECK(distance(49.0f, -100.0f, false) < 1);          // US and Canada: a long straight line
  CHECK(distance(-34.0f, 18.35f, true) < 4);           // Cape Town
  CHECK(distance(50.9014f, 4.4844f, false) > 30);      // Brussels: far from any border

  // Everywhere: inside the circle, never out of space for good, and finished quickly
  int most = 0, pieces = 0;
  for (int lat = -90; lat <= 90; lat += 6)
    for (int lon = -180; lon <= 180; lon += 6) {
      o.prepare(lat, lon, 108, 115);
      int n = 0;
      o.each([&](int x0, int y0, int x1, int y1, bool) {
        n++;
        if (x0 * x0 + y0 * y0 > 117 * 117 || x1 * x1 + y1 * y1 > 117 * 117) failures++;
      });
      if (o.size() > most) most = o.size(), pieces = n;
    }
  printf("outlines: at most %d of %d points, %d pieces\n", most, Outline::MAX_POINTS, pieces);
  CHECK(most > 500 && most < Outline::MAX_POINTS - 3);
  // Across the date line: the same coast (Fiji) from both sides
  o.prepare(-16.8f, 179.9f, 50, 115);
  int west = o.size();
  o.prepare(-16.8f, -179.9f, 50, 115);
  CHECK(west > 20 && o.size() > 20);

  // A missing or damaged file must not crash
  for (size_t cut : {(size_t)0, (size_t)3, (size_t)4, (size_t)9, map.size() / 2 + 1}) {
    static std::string part;
    part = map.substr(0, cut);
    o.setMap(data(part), part.size());
    o.prepare(50.9f, 4.5f, 108, 115);
  }

  static AircraftList real;
  parse(slurp("sample-ac.json"), real);
  static Radar radar, off;
  for (Radar* r : {&radar, &off}) {
    r->setHome(HOME_LAT, HOME_LON);
    r->setMetric(true);
    r->setMap(data(map), map.size());
  }
  for (int range : {50, 100, 200}) {
    testHalves(g, [&](lgfx::LGFX_Sprite& c) { radar.draw(c, real, 102700); });
    radar.draw(g, real, 102700);
    save(g, ("outline-" + std::to_string(range)).c_str());
    radar.turn(1, real, 102700);
  }
  auto count = [&](uint32_t colour) {
    int n = 0;
    for (int i = 0; i < 240 * 240; i++) n += ((uint8_t*)g.getBuffer())[i] == colour;
    return n;
  };
  CHECK(count(palette::BORDER) > 100 && count(palette::COAST) > 100);
  off.setOutlines(false);
  off.draw(g, real, 102700);
  CHECK(!count(palette::BORDER) && !count(palette::COAST));
}

int main(int argc, char** argv) {
  outDir = argc > 1 ? argv[1] : ".";
  lgfx::LGFX_Sprite g;
  palette::begin(g);
  static uint8_t picture[240 * 240];
  g.setBuffer(picture, 240, 240, 8);

  // Geometry and dead reckoning
  Aircraft a{};
  a.lat = HOME_LAT + 1; a.lon = HOME_LON; a.speedKt = 360; a.trackDeg = 90; a.positionMs = 1000;
  Relative r = relativeTo(a, HOME_LAT, HOME_LON, 1000);
  CHECK(fabsf(r.distanceNm() - 60) < 0.05f);
  CHECK(r.bearingDeg() < 0.1f || r.bearingDeg() > 359.9f);
  CHECK(fabsf(relativeTo(a, HOME_LAT, HOME_LON, 11000).eastNm - 1) < 0.01f);
  CHECK(fabsf(relativeTo(a, HOME_LAT, HOME_LON, 999000).eastNm - 3) < 0.01f);  // capped
  CHECK(fabsf(relativeTo(a, HOME_LAT, HOME_LON, 0).eastNm) < 0.01f);  // not backwards
  a.positionMs = 0xFFFFF000u;  // millis() wraps after 49 days
  CHECK(fabsf(relativeTo(a, HOME_LAT, HOME_LON, 5904).eastNm - 1) < 0.01f);

  testHalves(g, [](lgfx::LGFX_Sprite& c) { screens::message(c, "ADS-B radar", "Starting", "Data"); });
  testHalves(g, [](lgfx::LGFX_Sprite& c) { screens::qr(c, "Title", "http://192.168.4.1/", "one", "two"); });
  testHalves(g, [](lgfx::LGFX_Sprite& c) {
    static const char* lines[] = {"One", "Two", "Three", "Four"};
    screens::menu(c, lines, 4, 1);
  });
  {
    static AircraftList real;
    static Radar radar;
    parse(slurp("sample-ac.json"), real);
    radar.setHome(HOME_LAT, HOME_LON);
    radar.setStatus("No data");
    radar.newPositions(real);
    for (int step = 0; step < 12; step++) {
      if (step == 5) radar.turn(-9, real, 101000);
      if (step >= 5) radar.click(real, 101000), radar.doubleClick(real, 101000);
      if (step >= 9) radar.click(real, 101000);
      testHalves(g, [&](lgfx::LGFX_Sprite& c) { radar.draw(c, real, 101000 + step * 333); });
      radar.turn(1, real, 101000);
    }
  }
  testPhoto(g);
  testShapes(g);
  testSettings();
  testButton();
  testTracks();
  testTrace(g);
  testPhosphor(g);
  testFollow(g);
  testOutline(g);
  const char* lines[] = {"Units: km", "Sweep effect: on", "Outlines: on", "Settings page", "Close"};
  screens::menu(g, lines, 5, 1);
  save(g, "menu");
  testParser(g);
  screens::qr(g, "1. Scan to set up", "WIFI:T:WPA;S:adsb-radar;P:12345678;;", "adsb-radar", "key 12345678");
  save(g, "setup-1");
  screens::qr(g, "2. Open this page", "http://192.168.4.1/", "192.168.4.1", "");
  save(g, "setup-2");
  screens::message(g, "Connecting", "my-home-network", "Data: adsb.fi");
  save(g, "connecting");

  AircraftList list;
  simulator::begin(0);
  simulator::snapshot(list, 0);
  Radar radar;
  radar.setHome(HOME_LAT, HOME_LON);

  // Zoom, including both end stops
  const int ranges[] = {5, 10, 25, 50, 100};
  radar.turn(-20, list, 0);
  for (int want : ranges) {
    CHECK(radar.rangeNm() == want);
    radar.draw(g, list, 700);
    save(g, ("range-" + std::to_string(want)).c_str());
    radar.turn(1, list, 0);
  }
  CHECK(radar.rangeNm() == 100);

  // Selection starts at the nearest, visits everyone once, and wraps both ways
  radar.click(list, 0);
  CHECK(radar.selecting());
  std::string first = radar.selectedHex(), seen;
  CHECK(first == "SIM011");  // SIM014 is nearer, but on the ground
  for (int i = 0; i < list.count - 1; i++) {  // all but the one on the ground
    CHECK(seen.find(radar.selectedHex()) == std::string::npos);
    seen += radar.selectedHex();
    radar.turn(1, list, 0);
  }
  CHECK(first == radar.selectedHex());
  radar.turn(-1, list, 0);
  radar.turn(1, list, 0);
  CHECK(first == radar.selectedHex());
  radar.click(list, 0);
  CHECK(!radar.selecting());

  // One picture per aircraft panel at 25 nm
  radar.turn(-2, list, 0);
  radar.click(list, 0);
  for (int i = 0; i < 9; i++) {
    radar.draw(g, list, 700);
    save(g, (std::string("select-") + radar.selectedHex()).c_str());
    radar.turn(1, list, 0);
  }

  // Metric: round zoom steps, converted panel, same aircraft positions
  radar.setMetric(true);
  CHECK(radar.range() == 50 && fabsf(radar.rangeNm() - 26.998f) < 0.01f);
  radar.draw(g, list, 700);
  save(g, "metric-select");
  radar.click(list, 0);
  radar.turn(-9, list, 0);
  for (int want : {10, 20, 50, 100, 200}) {
    CHECK(radar.range() == want);
    radar.draw(g, list, 700);
    save(g, ("metric-" + std::to_string(want)).c_str());
    radar.turn(1, list, 0);
  }
  radar.turn(-2, list, 0);
  radar.setMetric(false);
  CHECK(radar.range() == 25 && radar.rangeNm() == 25);
  radar.click(list, 0);
  screens::qr(g, "Click to close", "http://192.168.100.100/", "192.168.100.100", "turn: units (km)");
  save(g, "settings");

  // A selected aircraft that vanishes, an empty sky, and a full one
  AircraftList other;
  radar.draw(g, other, 700);
  save(g, "select-lost");
  radar.turn(1, other, 0);
  radar.click(other, 0);
  radar.click(other, 0);
  radar.draw(g, other, 700);
  save(g, "select-none");
  radar.click(other, 0);
  for (other.count = 0; other.count < MAX_AIRCRAFT; other.count++) {
    Aircraft& o = other.items[other.count];
    o = list.items[other.count % list.count];
    snprintf(o.hex, sizeof(o.hex), "F%05d", other.count);
    o.lat = HOME_LAT + 0.35f * sinf(other.count * 2.4f) * sqrtf(other.count / 128.0f);
    o.lon = HOME_LON + 0.55f * cosf(other.count * 2.4f) * sqrtf(other.count / 128.0f);
  }
  radar.draw(g, other, 700);
  save(g, "full");

  // Extra pictures to try, given on the command line
  for (int i = 2; i < argc; i++)
    if (!showPhoto(slurp(argv[i]), g, ("photo-" + std::to_string(i - 1)).c_str())) printf("cannot show %s\n", argv[i]);

  // An hour of simulated flight must stay sane
  for (uint32_t t = 0; t < 3600000; t += 5000) {
    simulator::snapshot(list, t);
    for (int i = 0; i < list.count; i++)
      CHECK(relativeTo(list.items[i], HOME_LAT, HOME_LON, t).distanceNm() < 110);
    radar.draw(g, list, t);
  }

  printf(failures ? "%d checks FAILED\n" : "all checks passed\n", failures);
  return failures != 0;
}
