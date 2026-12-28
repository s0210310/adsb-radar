#pragma once
#include <stddef.h>
#include <stdint.h>

// Aircraft photos from airport-data.com: small JPEG thumbnails, looked up by registration.

// Collects a JPEG while it downloads, leaving out metadata. Some 3 KB pictures come with
// 20 KB of it, which would not fit in memory next to the secure connection.
class JpegCollector {
 public:
  ~JpegCollector();
  bool write(const uint8_t* data, size_t length);  // false: give up
  bool complete() const { return state_ == State::Done && width_ && height_; }
  int width() const { return width_; }
  int height() const { return height_; }
  size_t size() const { return size_; }
  uint8_t* release();  // the caller must free() it

 private:
  enum class State { Start, Marker, Length, Segment, Picture, Done, Failed };
  bool put(uint8_t b);
  State state_ = State::Start;
  uint8_t* data_ = nullptr;
  size_t size_ = 0, capacity_ = 0;
  uint8_t head_[4];
  int headSize_ = 0, left_ = 0, position_ = 0, width_ = 0, height_ = 0;
  uint8_t marker_ = 0, last_ = 0;
};

// Reads the reply to a photo search. False if there is no photo, or the address is not
// on airport-data.com.
bool parsePhotoReply(const char* json, char* url, size_t urlSize, char* credit, size_t creditSize);

// The small fonts only have ASCII: "José" becomes "Jose", other characters "?".
void toAscii(const char* utf8, char* out, size_t size);

// Safe to put in a web address: letters, digits and dashes.
bool validRegistration(const char* text);
