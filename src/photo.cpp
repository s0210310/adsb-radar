#include "photo.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr size_t MAX_PICTURE = 16 * 1024, STEP = 1024;
}

JpegCollector::~JpegCollector() { free(data_); }

uint8_t* JpegCollector::release() {
  uint8_t* d = data_;
  data_ = nullptr;
  size_ = capacity_ = 0;
  return d;
}

bool JpegCollector::put(uint8_t b) {
  if (size_ == capacity_) {
    if (capacity_ >= MAX_PICTURE) return false;
    auto* grown = (uint8_t*)realloc(data_, capacity_ + STEP);
    if (!grown) return false;
    data_ = grown;
    capacity_ += STEP;
  }
  data_[size_++] = b;
  return true;
}

bool JpegCollector::write(const uint8_t* in, size_t n) {
  for (size_t i = 0; i < n && state_ != State::Failed; i++) {
    uint8_t b = in[i];
    bool ok = true;
    switch (state_) {
      case State::Start:  // FF D8
        ok = b == (headSize_ ? 0xD8 : 0xFF) && put(b);
        if (++headSize_ == 2) state_ = State::Marker, headSize_ = 0;
        break;
      case State::Marker:  // FF xx, possibly with extra FFs in between
        if (!headSize_) {
          ok = b == 0xFF;
          headSize_ = 1;
        } else if (b != 0xFF) {
          marker_ = b;
          headSize_ = 0;
          state_ = State::Length;
          // Only the ordinary kind of JPEG can be decoded here, not progressive ones.
          bool frame = b >= 0xC0 && b <= 0xCF && b != 0xC4 && b != 0xC8 && b != 0xCC;
          ok = b >= 0xC0 && b != 0xD8 && b != 0xD9 && (!frame || b == 0xC0);
        }
        break;
      case State::Length:
        head_[headSize_++] = b;
        if (headSize_ < 2) break;
        left_ = (head_[0] << 8 | head_[1]) - 2;
        position_ = headSize_ = 0;
        ok = left_ >= 0;
        // Leave out E0-EF (camera data, previews, colour profiles) and FE (comments).
        if (marker_ < 0xE0) ok = ok && put(0xFF) && put(marker_) && put(head_[0]) && put(head_[1]);
        state_ = left_ > 0 ? State::Segment : State::Marker;
        if (marker_ == 0xDA && left_ <= 0) ok = false;
        break;
      case State::Segment:
        if (marker_ < 0xE0) ok = put(b);
        if (marker_ == 0xC0) {  // precision, height, width
          if (position_ == 1 || position_ == 2) height_ = height_ << 8 | b;
          if (position_ == 3 || position_ == 4) width_ = width_ << 8 | b;
        }
        position_++;
        if (--left_ == 0) state_ = marker_ == 0xDA ? State::Picture : State::Marker, last_ = 0;
        break;
      case State::Picture:
        ok = put(b);
        if (last_ == 0xFF && b == 0xD9) state_ = State::Done;
        last_ = b;
        break;
      default:  // Done: ignore anything after the end
        break;
    }
    if (!ok) state_ = State::Failed;
  }
  return state_ != State::Failed;
}

bool parsePhotoReply(const char* json, char* url, size_t urlSize, char* credit, size_t creditSize) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  const char* image = doc["data"][0]["image"] | "";
  if (strncmp(image, "https://airport-data.com/", 25) &&
      strncmp(image, "https://www.airport-data.com/", 29)) return false;
  if (strlen(image) >= urlSize) return false;
  for (const char* p = image; *p; p++)
    if (*p <= ' ' || *p > '~') return false;
  strcpy(url, image);
  toAscii(doc["data"][0]["photographer"] | "", credit, creditSize);
  return true;
}

void toAscii(const char* in, char* out, size_t size) {
  static const char latin[] =  // U+00C0 to U+00FF
      "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  size_t n = 0;
  while (*in && n + 1 < size) {
    uint8_t c = *in++;
    if (c < 0x80) {
      out[n++] = c < ' ' ? ' ' : c;
      continue;
    }
    int code = c < 0xE0 ? c & 0x1F : 0x10000;
    while ((*in & 0xC0) == 0x80) code = code << 6 | (*in++ & 0x3F);
    out[n++] = code >= 0xC0 && code <= 0xFF ? latin[code - 0xC0] : '?';
  }
  out[n] = 0;
}

bool validRegistration(const char* t) {
  if (!*t) return false;
  for (; *t; t++)
    if (!isalnum((unsigned char)*t) && *t != '-') return false;
  return true;
}
