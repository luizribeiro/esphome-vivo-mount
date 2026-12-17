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
  FORGET_REMOTE = 3,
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

constexpr bool direction(Key key) {
  return key == Key::UP || key == Key::DOWN || key == Key::LEFT || key == Key::RIGHT;
}
constexpr bool valid_hold(Key key, uint32_t ms) {
  return direction(key) && ms >= 100 && ms <= 30000;
}

// Keep the working three-frame tap. Longer holds use the measured typical
// interval, not a replay of one handheld's incidental timing variations.
constexpr uint32_t TAP_US[] = {30041, 20690, 22025};
constexpr uint32_t RELEASE_US = 4593;
constexpr unsigned RELEASE_FRAMES = 11;

struct Gesture {
  uint8_t command;
  uint32_t duration_us;

  // Offsets for the next press or the start of release.
  constexpr uint32_t next(unsigned index, uint32_t elapsed) const {
    const uint32_t gap = index < 3 ? TAP_US[index] : 30000;
    return elapsed + gap + 10000 > duration_us ? duration_us : elapsed + gap;
  }
};

constexpr Gesture gesture(Key key, uint32_t ms = 0) {
  // MM070 saves after 2 s. Add 150 ms of margin to the preset hold.
  if (key == Key::MEM1) return {uint8_t(Key::POSITION_1), 2150000};
  if (key == Key::MEM2) return {uint8_t(Key::POSITION_2), 2150000};
  if (key == Key::LEARN_REMOTE || key == Key::FORGET_REMOTE) return {0, 0};
  if (direction(key)) return {uint8_t(key), ms ? ms * 1000 : 240000};
  return {uint8_t(key), TAP_US[0] + TAP_US[1] + TAP_US[2]};
}
}  // namespace esphome::vivo_mount
