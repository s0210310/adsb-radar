#pragma once
// ESP32-WROOM-32D dev board (HW-394, 30 pins, USB-C)

// Display: GC9A01 module M128-240240-8-V1.0. All on the board's D23 side.
constexpr int PIN_TFT_SDA = 23;  // SPI MOSI
constexpr int PIN_TFT_SCL = 18;  // SPI clock
constexpr int PIN_TFT_CS  = 22;
constexpr int PIN_TFT_DC  = 21;
constexpr int PIN_TFT_RES = 19;
constexpr int PIN_TFT_BLK = 4;   // backlight, PWM

// Rotary encoder. These pins have internal pull-ups (34, 35, VP, VN do not).
constexpr int PIN_ENC_A  = 32;   // CLK
constexpr int PIN_ENC_B  = 33;   // DT
constexpr int PIN_ENC_SW = 25;   // push switch, active low

// Quadrature steps per click: 4 on most EC11/KY-040, 2 on some.
constexpr int ENC_STEPS_PER_DETENT = 4;
