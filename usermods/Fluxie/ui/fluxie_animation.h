#pragma once

#include <stdint.h>

namespace FluxieMotion {
  constexpr uint32_t NAVIGATION_MS = 304;
  constexpr uint32_t TRANSITION_MS = 299;
  constexpr uint32_t ROOT_TRANSITION_MS = 389;
}

// retarget from the current value.
class FluxieAnimatedValue {
public:
  void reset(float value) { from = to = value; duration = 0; }
  float target() const { return to; }
  bool active(uint32_t now) const { return duration && uint32_t(now - started) < duration; }
  float value(uint32_t now) const {
    if (!active(now)) return to;
    float t = float(uint32_t(now - started)) / duration;
    t = 1.0f - t;
    return to + (from - to) * t * t * t; // ease-out cubic
  }
  void animateTo(float target, uint32_t now, uint32_t durationMs) {
    from = value(now);
    to = target;
    started = now;
    duration = durationMs;
  }
private:
  float from = 0;
  float to = 0;
  uint32_t started = 0;
  uint32_t duration = 0;
};
