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
  MEM1 = 1,  // Local gestures. Both reuse a preset command on the air.
  MEM2 = 2,
  POSITION_1 = 0xfe,
  POSITION_2 = 0xe7,
  UP = 0xfb,
  DOWN = 0xfd,
  LEFT = 0xfc,
  RIGHT = 0xf3,
  OK = 0xf9,
  SET = 0x7f
};

constexpr bool saves_position(Key key) { return key == Key::MEM1 || key == Key::MEM2; }
constexpr Key air_key(Key key) {
  if (key == Key::MEM1) return Key::POSITION_1;
  if (key == Key::MEM2) return Key::POSITION_2;
  return key;
}
// MEM repeats the preset while held. The MM070 manual specifies 2 s to
// save. Add 150 ms of margin for a one-shot button in Home Assistant.
constexpr uint32_t SAVE_MS = 2150;
constexpr bool direction(Key key) {
  return key == Key::UP || key == Key::DOWN || key == Key::LEFT || key == Key::RIGHT;
}
constexpr bool valid_hold(Key key, uint32_t ms) {
  return direction(key) && ms >= 100 && ms <= 30000;
}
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
  return frame < press_frames(key) ? static_cast<uint8_t>(air_key(key)) : 0xff;
}
constexpr uint32_t repeat_us(unsigned frame) {
  constexpr uint32_t press[] = {30041, 20690, 22025, 30040, 39391, 28705, 32711,
                                39391, 23361, 32711, 22026, 24697, 32711, 30041,
                                20690, 34048, 35383, 35384, 35383, 34047};
  return press[frame % (sizeof(press) / sizeof(press[0]))];
}
constexpr uint32_t spacing_us(Key key, unsigned frame) {
  return frame < press_frames(key) ? repeat_us(frame) : 4593;
}

// Keep the final release at the requested deadline. Merge a sub-10 ms
// remainder into the previous interval instead of sending an extra press.
constexpr uint32_t hold_interval(unsigned frame, uint32_t remaining) {
  const auto gap = repeat_us(frame);
  return remaining < gap + 10000 ? remaining : gap;
}
}  // namespace esphome::vivo_mount
