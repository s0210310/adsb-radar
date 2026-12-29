#include "palette.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <math.h>

namespace palette {
bool begin(lgfx::LGFX_Sprite& s) {
  s.setColorDepth(lgfx::palette_8bit);
  if (!s.createPalette()) return false;
  auto set = [&](uint32_t index, uint32_t rgb, float level) {
    auto part = [&](int shift) { return (uint8_t)lroundf((rgb >> shift & 255) * level); };
    s.setPaletteColor(index, part(16), part(8), part(0));
  };
  set(BLACK, 0x000000, 1);
  set(WHITE, 0xFFFFFF, 1);
  set(RING, 0x006D00, 1);
  set(GREEN, 0x00DB00, 1);
  set(BEAM, 0x00FF00, 1);
  set(WARNING, 0xFF4900, 1);
  set(BORDER, 0x787878, 1);
  set(COAST, 0x2060C0, 1);
  for (int i = 0; i < SWEEP_STEPS; i++) set(SWEEP + i, 0x007800, 1 - (float)i / SWEEP_STEPS);
  const uint32_t aircraft[] = {0xFFB600, 0x00FFFF, 0xFF92FF, 0x929292};
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < FADE_STEPS; i++)
      set(LOW_ALT + c * FADE_STEPS + i, aircraft[c], 1 - (1 - FADED) * i / (FADE_STEPS - 1));
  return true;
}
}  // namespace palette
