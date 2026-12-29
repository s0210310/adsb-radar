#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "encoder.h"
#include "palette.h"
#include "radar.h"
#include "screens.h"
#ifdef SIMULATE
#include "simulator.h"
#else
#include <WiFi.h>
#include "feed.h"
#include "network.h"
#endif

static RadarDisplay tft;
static lgfx::LGFX_Sprite frame(&tft);
static Radar radar;
// assets/map.bin, see platformio.ini
extern const uint8_t mapStart[] asm("_binary_assets_map_bin_start");
extern const uint8_t mapEnd[] asm("_binary_assets_map_bin_end");
static AircraftList aircraft;

// The picture is drawn in two halves that share one buffer of 28.8 KB. A full one would
// not leave enough memory for the secure connection to the aircraft feed, which briefly
// needs over 60 KB.
constexpr int HALF = 120;
static uint8_t* halfBuffer;

// Aims the drawing buffer at one half. The sprite believes it is 240 x 240; the clip
// rectangle keeps all drawing inside the rows that really exist.
static void selectHalf(int half) {
  frame.setBuffer(halfBuffer - half * HALF * 240, 240, 240, 8);
  frame.setClipRect(0, half * HALF, 240, HALF);
}

// Send only what the round glass shows: a fifth of the square is hidden corners.
static void pushHalf(int half) {
  constexpr int BAND = 8;
  tft.startWrite();
  for (int y = half * HALF; y < (half + 1) * HALF; y += BAND) {
    // Widest row of the band is the one closest to the middle.
    float dy = y + BAND <= 120 ? 120 - (y + BAND) : max(0, y - 120);
    int width = min(120, (int)ceilf(sqrtf(120 * 120 - dy * dy)) + 1);
    tft.setClipRect(120 - width, y, 2 * width, BAND);
    frame.pushSprite(0, 0);
  }
  tft.clearClipRect();
  tft.endWrite();
}

struct Input {
  int clicks = 0;
  bool press = false, twice = false, hold = false;
};

// The serial monitor can stand in for the knob.
static Input readInput() {
  Input in;
  in.clicks = encoder::takeClicks();
  encoder::Press p = encoder::takePress();
  in.press = p == encoder::Press::Short;
  in.twice = p == encoder::Press::Double;
  in.hold = p == encoder::Press::Long;
  while (Serial.available()) {
    int key = Serial.read();
    if (key == '+') in.clicks++;
    if (key == '-') in.clicks--;
    if (key == 'c') in.press = true;
    if (key == 'd') in.twice = true;
    if (key == 'h') in.hold = true;
  }
  return in;
}

// What differs between the real radar and the demo.
static void saveDisplay();
static void showAddress();
static void trackingStarted(const char* hex);

static bool metric = false, phosphor = true, outlines = true;
static bool menuOpen = false;

static void applyDisplay() {
  radar.setMetric(metric);
  radar.setPhosphor(phosphor);
  radar.setOutlines(outlines);
}

// Options menu. Returns false when it is closed and the radar should be drawn.
static bool runMenu(const Input& in) {
  enum { UNITS, SWEEP, OUTLINES, ADDRESS, CLOSE, COUNT };
  bool& open = menuOpen;
  static bool addressOpen = false;
  static int line = 0;
  bool pressed = in.press || in.twice;

  if (addressOpen) {
    if (pressed || in.hold) addressOpen = false;
    else showAddress();
    if (addressOpen) return true;
  } else if (in.hold) {
    open = !open;
    line = 0;
  } else if (open) {
    line = constrain(line + in.clicks, 0, COUNT - 1);
    if (pressed) {
      if (line == UNITS) metric = !metric;
      if (line == SWEEP) phosphor = !phosphor;
      if (line == OUTLINES) outlines = !outlines;
      if (line == ADDRESS) addressOpen = true;
      if (line == CLOSE) open = false;
      if (line == UNITS || line == SWEEP || line == OUTLINES) {
        applyDisplay();
        saveDisplay();
        Serial.printf("units %s, sweep effect %s, outlines %s\n", radar.distanceUnit(),
                      phosphor ? "on" : "off", outlines ? "on" : "off");
      }
      if (!open) return true;  // this click must not reach the radar as well
    }
  }
  if (!open) return false;
  const char* lines[COUNT] = {metric ? "Units: km" : "Units: nautical",
                              phosphor ? "Sweep effect: on" : "Sweep effect: off",
                              outlines ? "Outlines: on" : "Outlines: off",
                              "Settings page", "Close"};
  screens::menu(frame, lines, COUNT, line);
  return true;
}

// Photo of the selected aircraft. The picture buffer only has colours for the radar, so
// the photo is drawn straight onto the display, once, and the screen is then left alone.
#ifndef SIMULATE
static bool photoOpen = false, photoDrawn = false;
static char photoHex[8], photoTitle[20];
static feed::Photo* photo = nullptr;

static void closePhoto() {
  photoOpen = photoDrawn = false;
  delete photo;
  photo = nullptr;
}

static bool runPhoto(const Input& in) {
  if (photoOpen && (in.press || in.twice || in.hold)) {
    closePhoto();
    return true;
  }
  const Aircraft* a = in.hold && !menuOpen ? radar.selectedAircraft(aircraft) : nullptr;
  if (!photoOpen && a) {
    photoOpen = true;
    strlcpy(photoHex, a->hex, sizeof(photoHex));
    snprintf(photoTitle, sizeof(photoTitle), "%s  %s", a->registration[0] ? a->registration : a->hex, a->type);
    feed::requestPhoto(a->hex, a->registration);
  }
  if (!photoOpen) return false;
  if (!photo) screens::message(frame, photoTitle, "Loading photo", "");
  else if (photo->status == feed::Photo::Status::Ok) screens::photoFrame(frame, photoTitle, photo->credit);
  else screens::message(frame, photoTitle, photo->status == feed::Photo::Status::None
                        ? "No photo found" : "Could not load photo", "Click to close");
  return true;
}

// Before a frame: collects a finished download, so both halves show the same thing.
static void collectPhoto() {
  if (photo) return;
  photo = feed::takePhoto();
  if (photo && (!photoOpen || strcmp(photo->hex, photoHex))) {  // closed in the meantime
    delete photo;
    photo = nullptr;
  }
}

// After a frame: the text is on the display, now the photo can join it.
static void drawPhoto() {
  if (!photoOpen || !photo || photo->status != feed::Photo::Status::Ok) return;
  float scale = min(240.0f / photo->width, (float)screens::PHOTO_HEIGHT / photo->height);
  int w = photo->width * scale, h = photo->height * scale;
  bool ok = tft.drawJpg(photo->jpeg, photo->size, 120 - w / 2,
                        screens::PHOTO_TOP + (screens::PHOTO_HEIGHT - h) / 2, w, h, 0, 0, scale, scale);
  if (ok) photoDrawn = true;
  else photo->status = feed::Photo::Status::Failed;
  Serial.printf("photo drawn: %s\n", ok ? "ok" : "failed");
}
#else
constexpr bool photoDrawn = false;
static bool runPhoto(const Input&) { return false; }
static void collectPhoto() {}
static void drawPhoto() {}
#endif

static void runRadar(const Input& in, uint32_t now) {
  if (runPhoto(in) || runMenu(in)) return;
  if (in.clicks) radar.turn(in.clicks, aircraft, now);
  if (in.press) radar.click(aircraft, now);
  if (in.twice && radar.doubleClick(aircraft, now)) trackingStarted(radar.followedHex());
  if (in.clicks || in.press || in.twice) {
    if (radar.selecting()) Serial.printf("selected %s\n", radar.selectedHex());
    else Serial.printf("range %d %s, tracking %s\n", radar.range(), radar.distanceUnit(),
                       radar.followedHex()[0] ? radar.followedHex() : "nothing");
  }
  radar.draw(frame, aircraft, now);
}

#ifdef SIMULATE
static void saveDisplay() {}
static void showAddress() { screens::message(frame, "Demo", "No settings page", "Click to close"); }
static void trackingStarted(const char*) {}

static void startSource() {
  radar.setHome(HOME_LAT, HOME_LON);
  applyDisplay();
  simulator::begin(millis());
  simulator::snapshot(aircraft, millis());
  radar.newPositions(aircraft);
}

static void update(const Input& in, uint32_t now) {
  static uint32_t lastFeed = now;
  if (now - lastFeed >= FEED_INTERVAL_MS) {
    lastFeed = now;
    simulator::snapshot(aircraft, now);
    radar.newPositions(aircraft);
  }
  runRadar(in, now);
}
#else
static void saveDisplay() { network::setDisplay(metric, phosphor, outlines); }

static void showAddress() {
  String ip = WiFi.localIP().toString();
  screens::qr(frame, "Settings page", ("http://" + ip + "/").c_str(), ip.c_str(), "click to close");
}

static void trackingStarted(const char* hex) {
  uint32_t start;
  if (radar.trackStart(hex, start)) feed::requestHistory(hex, start);
}

static void startSource() {
  for (int half = 0; half < 2; half++) {
    selectHalf(half);
    screens::message(frame, "ADS-B radar", "Starting WiFi", "Data: adsb.fi");
    pushHalf(half);
  }
  network::begin();
}

static void update(const Input& in, uint32_t now) {
  static bool running = false;
  network::loop();

  if (network::state() == network::State::Connecting) {
    screens::message(frame, "Connecting", network::settings().ssid, "Data: adsb.fi");
    return;
  }
  if (network::state() == network::State::Setup) {
    if (network::phoneJoined()) {
      screens::qr(frame, "2. Open this page", "http://192.168.4.1/", "192.168.4.1", "");
    } else {
      char code[80], password[24];
      snprintf(code, sizeof(code), "WIFI:T:WPA;S:%s;P:%s;;", network::SETUP_SSID,
               network::setupPassword());
      snprintf(password, sizeof(password), "key %s", network::setupPassword());
      screens::qr(frame, network::setupReason()[0] ? "No WiFi: scan" : "1. Scan to set up", code,
                  network::SETUP_SSID, password);
    }
    return;
  }

  if (!running) {
    running = true;
    const Settings& s = network::settings();
    radar.setHome(s.lat, s.lon);
    metric = s.metric;
    phosphor = s.phosphor;
    outlines = s.outlines;
    applyDisplay();
    feed::begin(s, (int)ceilf(radar.rangeNm()));
  }
  if (feed::take(aircraft)) radar.newPositions(aircraft);
  static History history;
  if (feed::takeHistory(history)) radar.addHistory(history);

  radar.setStatus(feed::problem(now));
  runRadar(in, now);
  feed::setRange(radar.fetchNm(aircraft, now));
}
#endif

void setup() {
  Serial.begin(115200);
  Serial.println("\nadsb-radar");
  Serial.println("keys: + and - turn the knob, c clicks, d double-clicks, h holds it");

  tft.init();
  tft.fillScreen(0x000000u);
  tft.setBrightness(BRIGHTNESS);

  halfBuffer = (uint8_t*)malloc(240 * HALF);
  if (!halfBuffer || !palette::begin(frame)) {
    Serial.println("ERROR: could not allocate the frame buffer");
    while (true) delay(1000);
  }
  radar.setMap(mapStart, mapEnd - mapStart);
  encoder::begin();
  startSource();
}

void loop() {
  uint32_t now = millis();
  static uint32_t frames = 0, windowStart = now, slowest = 0;
  // The knob is only read for the first half; the second pass just draws the rest.
  collectPhoto();
  if (photoDrawn) {  // nothing to redraw; only wait for the knob
    selectHalf(0);
    update(readInput(), now);
    delay(10);
  } else for (int half = 0; half < 2; half++) {
    selectHalf(half);
    update(half ? Input() : readInput(), now);
    pushHalf(half);
    if (half) drawPhoto();
  }

  frames++;
  slowest = max<uint32_t>(slowest, millis() - now);
  if (now - windowStart >= 10000) {
    // MALLOC_CAP_8BIT: the usual figure includes some 40 KB that ordinary data cannot use.
    Serial.printf("%.1f fps, slowest frame %lu ms, free memory %u, lowest %u, largest block %u, "
                  "stack spare %u\n", frames * 1000.0f / (now - windowStart), (unsigned long)slowest,
                  heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                  heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                  uxTaskGetStackHighWaterMark(nullptr));
    frames = slowest = 0;
    windowStart = now;
  }
}
