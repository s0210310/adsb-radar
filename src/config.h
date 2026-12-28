#pragma once
// Centre of the demo with simulated aircraft (Brussels Airport). The real radar uses
// the location entered on the setup page.
constexpr float HOME_LAT = 50.9014f;
constexpr float HOME_LON = 4.4844f;

constexpr int BRIGHTNESS = 200;              // 0-255
constexpr unsigned long FEED_INTERVAL_MS = 5000;
// adsb.lol allows 500 requests a day without a key: this makes them last about 4 hours
constexpr unsigned long BACKUP_INTERVAL_MS = 30000;
