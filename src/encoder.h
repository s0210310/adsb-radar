#pragma once
#include <Arduino.h>
#include "button.h"

namespace encoder {
using Press = Button::Press;

void begin();
int takeClicks();  // detents turned since the last call, clockwise positive
bool isDown();
Press takePress(); // call often; Long fires while the button is still held
}
