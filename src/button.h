#pragma once
#include <stdint.h>

// Turns the raw switch level into clicks. A single click is only reported once it is
// certain that no second one follows.
class Button {
 public:
  enum class Press { None, Short, Double, Long };

  bool isDown() const { return down_; }

  Press update(bool raw, uint32_t now) {
    if (raw != raw_) {
      raw_ = raw;
      rawChangedAt_ = now;
    }
    if (raw_ != down_ && now - rawChangedAt_ >= DEBOUNCE_MS) {
      down_ = raw_;
      if (down_) {
        downAt_ = now;
        longSent_ = false;
      } else if (!longSent_) {
        if (waiting_) {
          waiting_ = false;
          return Press::Double;
        }
        waiting_ = true;
        releasedAt_ = now;
      }
    }
    if (down_ && !longSent_ && now - downAt_ >= LONG_MS) {
      longSent_ = true;
      waiting_ = false;
      return Press::Long;
    }
    if (waiting_ && !down_ && !raw_ && now - releasedAt_ >= DOUBLE_MS) {
      waiting_ = false;
      return Press::Short;
    }
    return Press::None;
  }

 private:
  static constexpr uint32_t DEBOUNCE_MS = 20, DOUBLE_MS = 300, LONG_MS = 700;
  bool raw_ = false, down_ = false, longSent_ = false, waiting_ = false;
  uint32_t rawChangedAt_ = 0, downAt_ = 0, releasedAt_ = 0;
};
