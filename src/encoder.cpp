#include "encoder.h"
#include "pins.h"

namespace encoder {
namespace {
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
volatile int32_t steps = 0;
volatile uint8_t lastState = 0;

Button button;

// Only valid quadrature transitions count, so contact bounce cancels itself out.
// Index: previous AB state << 2 | new AB state.
// DRAM_ATTR keeps the table readable while the flash cache is off.
const DRAM_ATTR int8_t TRANSITION[16] = {0, -1, 1, 0, 1, 0, 0, -1,
                                         -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR onEdge() {
  portENTER_CRITICAL_ISR(&mux);
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  steps += TRANSITION[(lastState << 2) | state];
  lastState = state;
  portEXIT_CRITICAL_ISR(&mux);
}
}  // namespace

void begin() {
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  delay(2);
  lastState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEdge, CHANGE);
}

int takeClicks() {
  portENTER_CRITICAL(&mux);
  int clicks = steps / ENC_STEPS_PER_DETENT;
  steps -= clicks * ENC_STEPS_PER_DETENT;
  portEXIT_CRITICAL(&mux);
  return clicks;
}

bool isDown() { return button.isDown(); }

Press takePress() { return button.update(digitalRead(PIN_ENC_SW) == LOW, millis()); }
}  // namespace encoder
