// Hardware test: display, backlight and rotary encoder. No WiFi yet.
// Works without the encoder connected; the screens then advance by themselves.
#include <Arduino.h>
#include "display.h"
#include "encoder.h"

static RadarDisplay tft;
static lgfx::LGFX_Sprite frame(&tft);

constexpr int CX = 120, CY = 120;
constexpr int PAGES = 3;
constexpr uint32_t AUTO_ADVANCE_MS = 6000;

static int page = 0;
static int counter = 0;
static int brightness = 200;
static bool encoderSeen = false;
static const char* lastPress = "none";
static uint32_t pageSince = 0;
static uint32_t fps = 0;

static void drawColours() {
  struct Band { uint32_t colour; const char* name; };
  static const Band bands[] = {{0xFF0000u, "RED"}, {0x00FF00u, "GREEN"},
                               {0x0000FFu, "BLUE"}, {0xFFFFFFu, "WHITE"}};
  frame.setTextDatum(middle_center);
  for (int i = 0; i < 4; i++) {
    frame.fillRect(0, i * 60, 240, 60, bands[i].colour);
    frame.setTextColor(i == 1 || i == 3 ? 0x000000u : 0xFFFFFFu);
    frame.drawString(bands[i].name, CX, i * 60 + 30, &fonts::FreeSansBold9pt7b);
  }
}

static void drawRadar() {
  frame.fillScreen(0x000000u);
  // The outer ring sits on the last visible pixel: it shows whether the bezel clips.
  for (int r : {119, 80, 40}) frame.drawCircle(CX, CY, r, 0x00A000u);
  frame.drawFastHLine(1, CY, 238, 0x006000u);
  frame.drawFastVLine(CX, 1, 238, 0x006000u);

  float a = (millis() % 4000) / 4000.0f * 2 * PI;
  frame.drawLine(CX, CY, CX + sinf(a) * 118, CY - cosf(a) * 118, 0x00FF00u);

  frame.setTextColor(0x00FF00u);
  frame.setTextDatum(middle_center);
  frame.drawString("N", CX, 12, &fonts::FreeSansBold9pt7b);
  frame.drawString(String(fps) + " fps", CX, 200, &fonts::Font2);
}

static void drawEncoder() {
  frame.fillScreen(0x000000u);
  frame.setTextDatum(middle_center);
  frame.setTextColor(0xFFFFFFu);
  frame.drawString("ENCODER", CX, 40, &fonts::FreeSansBold9pt7b);
  frame.drawString(String(counter), CX, 95, &fonts::Font7);
  frame.drawString(String("press: ") + lastPress, CX, 145, &fonts::Font2);
  frame.drawString(String("backlight: ") + brightness, CX, 165, &fonts::Font2);
  if (encoder::isDown()) frame.fillCircle(CX, 200, 12, 0x00FF00u);
  else frame.drawCircle(CX, 200, 12, 0x808080u);
}

static void nextPage() {
  page = (page + 1) % PAGES;
  pageSince = millis();
  Serial.printf("page %d\n", page);
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nadsb-radar hardware test");

  tft.init();
  tft.setBrightness(brightness);
  tft.fillScreen(0x000000u);

  // 8-bit colour: 57.6 KB instead of 115 KB, leaving room for WiFi and TLS later.
  frame.setColorDepth(8);
  if (!frame.createSprite(240, 240)) {
    Serial.println("ERROR: could not allocate the frame buffer");
    tft.setTextColor(0xFF0000u);
    tft.drawCenterString("no memory", CX, CY, &fonts::Font2);
    while (true) delay(1000);
  }
  encoder::begin();
  pageSince = millis();
  Serial.printf("free heap %lu, largest block %lu\n",
                (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMaxAllocHeap());
}

void loop() {
  if (int clicks = encoder::takeClicks()) {
    encoderSeen = true;
    counter += clicks;
    brightness = constrain(brightness + clicks * 10, 10, 255);
    tft.setBrightness(brightness);
    Serial.printf("turn %+d, counter %d, backlight %d\n", clicks, counter, brightness);
  }

  switch (encoder::takePress()) {
    case encoder::Press::Short:
      encoderSeen = true;
      lastPress = "short";
      Serial.println("short press");
      nextPage();
      break;
    case encoder::Press::Long:
      encoderSeen = true;
      lastPress = "long";
      counter = 0;
      Serial.println("long press, counter reset");
      break;
    case encoder::Press::Double:
      encoderSeen = true;
      lastPress = "double";
      Serial.println("double press");
      break;
    case encoder::Press::None:
      break;
  }

  if (!encoderSeen && millis() - pageSince >= AUTO_ADVANCE_MS) nextPage();

  if (page == 0) drawColours();
  else if (page == 1) drawRadar();
  else drawEncoder();
  frame.pushSprite(0, 0);

  static uint32_t frames = 0, windowStart = 0;
  frames++;
  uint32_t elapsed = millis() - windowStart;
  if (elapsed >= 1000) {
    fps = frames * 1000 / elapsed;
    frames = 0;
    windowStart = millis();
  }
}
