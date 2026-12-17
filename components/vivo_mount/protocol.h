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

// Local learning is a receiver operation, never a radio command.
enum class Key : uint8_t {
  LEARN_REMOTE = 0,
  POSITION_1 = 0xfe,
  POSITION_2 = 0xe7,
  UP = 0xfb,
  DOWN = 0xfd,
  LEFT = 0xfc,
  RIGHT = 0xf3,
  OK = 0xf9,
  SET = 0x7f
};

constexpr unsigned press_frames(Key key) {
  switch (key) {
    case Key::LEARN_REMOTE:
      return 0;
    case Key::UP:
    case Key::DOWN:
    case Key::LEFT:
    case Key::RIGHT:
      return 8;  // One bounded nudge, about 240 ms.
    default:
      return 3;
  }
}
constexpr unsigned RELEASE_FRAMES = 11;
constexpr uint8_t command_for(Key key, unsigned frame) {
  return frame < press_frames(key) ? static_cast<uint8_t>(key) : 0xff;
}
constexpr uint32_t spacing_us(Key key, unsigned frame) {
  constexpr uint32_t press[] = {30041, 20690, 22025, 30040, 39391, 28705, 32711,
                                39391, 23361, 32711, 22026, 24697, 32711, 30041,
                                20690, 34048, 35383, 35384, 35383, 34047};
  return frame < press_frames(key) ? press[frame % 20] : 4593;
}
}  // namespace esphome::vivo_mount
