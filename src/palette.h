#pragma once
#include <stdint.h>

namespace lgfx { inline namespace v1 { class LGFX_Sprite; } }

// The picture buffer holds one byte per pixel, which points into this table of 256
// colours. Fixed 8-bit colour would only have 4 to 8 levels per channel: far too few
// for a smooth fade. All drawing uses these numbers, never RGB values.
namespace palette {
constexpr int FADE_STEPS = 48;   // per aircraft colour
constexpr int SWEEP_STEPS = 16;

enum : uint32_t {
  BLACK, WHITE, RING, GREEN, BEAM, WARNING, BORDER, COAST,
  SWEEP,                                // brightest first
  LOW_ALT = SWEEP + SWEEP_STEPS,        // each followed by its own fade
  MID_ALT = LOW_ALT + FADE_STEPS,
  HIGH_ALT = MID_ALT + FADE_STEPS,
  NO_ALT = HIGH_ALT + FADE_STEPS,
  COUNT = NO_ALT + FADE_STEPS,
};
static_assert(COUNT <= 256, "too many colours");

constexpr float FADED = 0.4f;           // brightness at the end of a fade

// One of the four altitude colours at a brightness from 1 down to FADED.
inline uint32_t faded(uint32_t colour, float brightness) {
  int step = (int)((1 - brightness) / (1 - FADED) * (FADE_STEPS - 1) + 0.5f);
  return colour + (step < 0 ? 0 : step >= FADE_STEPS ? FADE_STEPS - 1 : step);
}

// Prepares a sprite. Follow with setBuffer(); createSprite() would discard the table.
bool begin(lgfx::v1::LGFX_Sprite& sprite);
}  // namespace palette
