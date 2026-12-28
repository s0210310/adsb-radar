#pragma once
#include "aircraft.h"
#include "settings.h"
#include "tracks.h"

// Downloads aircraft on the other CPU core, so the display never waits for it.
namespace feed {
void begin(const Settings& settings, int rangeNm);
void setRange(int rangeNm);          // zooming out fetches again promptly
bool take(AircraftList& out);        // true if there was new data
// Asks for the course flown before beforeMs (a millis() time). One request per call.
void requestHistory(const char* hex, uint32_t beforeMs);
bool takeHistory(History& out);

// Asks for a photo of an aircraft. The answer comes from takePhoto(), also if there is none.
struct Photo {
  enum class Status { Ok, None, Failed } status = Status::Failed;
  char hex[8] = "";
  char credit[36] = "";
  uint8_t* jpeg = nullptr;
  int size = 0, width = 0, height = 0;
  Photo() = default;
  Photo(const Photo&) = delete;
  ~Photo();
};
void requestPhoto(const char* hex, const char* registration);
Photo* takePhoto();  // null until there is one; delete it after use
const char* problem(uint32_t nowMs); // "" while data is flowing
}
