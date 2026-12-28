#include "screens.h"
#include "palette.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/utility/lgfx_qrcode.h>

namespace screens {
namespace {
constexpr int CX = 120;
void frame(lgfx::LGFX_Sprite& g) {
  g.fillScreen(palette::BLACK);
  g.drawCircle(CX, 120, 116, palette::RING);
  g.setTextDatum(lgfx::middle_center);
}

// LovyanGFX's own qrcode() loses most black modules with some compilers (its C code
// returns a bool that is not 0 or 1), so read the module bits directly.
void drawQr(lgfx::LGFX_Sprite& g, const char* text, int x, int y, int w) {
  constexpr int MAX_VERSION = 5;  // up to 106 characters
  static uint8_t modules[(37 * 37 + 7) / 8];
  g.fillRect(x, y, w, w, palette::WHITE);
  for (int version = 1; version <= MAX_VERSION; version++) {
    QRCode code;
    if (lgfx_qrcode_initText(&code, modules, version, 0, text)) continue;
    int size = code.size;
    int cell = w / (size + 4);  // at least two cells of white border
    int offset = (w - size * cell) / 2;
    for (int row = 0; row < size; row++)
      for (int col = 0; col < size; col++) {
        int bit = row * size + col;
        if (modules[bit >> 3] >> (7 - (bit & 7)) & 1)
          g.fillRect(x + offset + col * cell, y + offset + row * cell, cell, cell, palette::BLACK);
      }
    return;
  }
}
}  // namespace

void message(lgfx::LGFX_Sprite& g, const char* title, const char* line1, const char* line2) {
  frame(g);
  g.setTextColor(palette::GREEN);
  g.drawString(title, CX, 92, &lgfx::fonts::FreeSansBold9pt7b);
  g.setTextColor(palette::WHITE);
  g.drawString(line1, CX, 122, &lgfx::fonts::Font2);
  g.drawString(line2, CX, 144, &lgfx::fonts::Font2);
}

void qr(lgfx::LGFX_Sprite& g, const char* title, const char* code, const char* line1,
        const char* line2) {
  frame(g);
  g.setTextColor(palette::GREEN);
  g.drawString(title, CX, 25, &lgfx::fonts::Font2);
  drawQr(g, code, CX - 66, 38, 132);
  g.setTextColor(palette::WHITE);
  g.drawString(line1, CX, 183, &lgfx::fonts::Font2);
  g.drawString(line2, CX, 203, &lgfx::fonts::Font2);
}

void photoFrame(lgfx::LGFX_Sprite& g, const char* title, const char* credit) {
  g.fillScreen(palette::BLACK);
  g.setTextDatum(lgfx::middle_center);
  g.setTextColor(palette::GREEN);
  g.drawString(title, CX, 25, &lgfx::fonts::Font2);
  g.setTextColor(palette::WHITE);
  g.drawString(credit, CX, 208, &lgfx::fonts::Font0);
  g.setTextColor(palette::GREEN);
  g.drawString("airport-data.com", CX, 221, &lgfx::fonts::Font0);
}

void menu(lgfx::LGFX_Sprite& g, const char* const* lines, int count, int highlighted) {
  frame(g);
  g.setTextColor(palette::GREEN);
  g.drawString("Options", CX, 38, &lgfx::fonts::FreeSansBold9pt7b);
  for (int i = 0; i < count; i++) {
    int y = 78 + i * 32;
    if (i == highlighted) g.fillRoundRect(CX - 84, y - 14, 168, 28, 6, palette::RING);
    g.setTextColor(palette::WHITE);
    g.drawString(lines[i], CX, y, &lgfx::fonts::Font2);
  }
}
}  // namespace screens
