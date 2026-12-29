#pragma once
#include <stddef.h>

struct Settings {
  char ssid[33] = "";
  char password[65] = "";
  float lat = 0, lon = 0;
  bool hasLocation = false;
  bool metric = false;   // km, km/h and metres instead of nm, knots and feet
  bool phosphor = true;  // aircraft appear and fade with the sweep
  bool outlines = true;  // country borders and coasts
  char feedUrl[161] = "";  // empty: adsb.fi, with adsb.lol as backup
};

// "50.9014, 4.4844", as copied from a map. False if it is not a valid position.
bool parseLocation(const char* text, float& lat, float& lon);

// Fills {lat}, {lon} and {dist} in a feed address. False if it does not fit.
bool buildFeedUrl(char* out, size_t size, const char* pattern, float lat, float lon, int distNm);

bool validFeedUrl(const char* url);
