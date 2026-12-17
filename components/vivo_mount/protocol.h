#pragma once
#include <stdint.h>

namespace esphome::vivo_mount {
struct Payload {
  uint8_t header, high, middle, low, command, checksum;
};

constexpr Payload encode(uint32_t id, uint8_t command) {
  Payload p{0xa5, uint8_t(id >> 16), uint8_t(id >> 8), uint8_t(id), command, 0};
  p.checksum = uint8_t(p.header + p.high + p.middle + p.low + command);
  return p;
}

// Accept only SET from the handheld, never a motion or release frame.
class Learner {
 public:
  constexpr bool observe(Payload p, uint32_t now) {
    const uint32_t id = (uint32_t(p.high) << 16) | (uint32_t(p.middle) << 8) | p.low;
    if (p.header != 0xa5 || p.command != 0x7f || p.checksum != encode(id, p.command).checksum)
      return false;
    const uint32_t delta = now - last_;
    if (id == candidate_ && delta < 10000) return false;
    const bool confirmed = id == candidate_ && delta <= 500000;
    candidate_ = id;
    last_ = now;
    return confirmed;
  }
  constexpr uint32_t id() const { return candidate_; }

 private:
  uint32_t candidate_ = UINT32_MAX, last_ = 0;
};

// Three press frames and eleven release frames. Deadlines are relative to
// the previous frame start, including the transition to release.
constexpr unsigned FRAMES = 14;
constexpr uint8_t command_for(unsigned preset, unsigned frame) {
  return frame >= 3 ? 0xff : (preset == 0 ? 0xfe : 0xe7);
}
constexpr uint32_t spacing_us(unsigned frame) {
  constexpr uint32_t press[] = {30041, 20690, 22025};
  return frame < 3 ? press[frame] : 4593;
}
}  // namespace esphome::vivo_mount
