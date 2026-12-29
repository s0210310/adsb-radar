#pragma once
#include "settings.h"

// WiFi connection plus the settings page. The page is served on the radar's own
// WiFi during setup, and on the home network afterwards.
namespace network {
enum class State { Connecting, Setup, Online };

void begin();
void loop();
State state();
const Settings& settings();
void setDisplay(bool metric, bool phosphor, bool outlines);  // remembered across restarts
bool phoneJoined();             // during setup: a phone is on the radar's WiFi
const char* setupPassword();
const char* setupReason();      // why setup is showing, may be empty
extern const char* const SETUP_SSID;
}
