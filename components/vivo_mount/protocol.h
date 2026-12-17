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
