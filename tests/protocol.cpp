#include "components/vivo_mount/protocol.h"
using namespace esphome::vivo_mount;

// Synthetic input. No captured IDs or hardware required.
constexpr auto p = encode(0x010203, gesture(Key::POSITION_1).command);
static_assert(p.header == 0xa5 && p.high == 1 && p.middle == 2 && p.low == 3);
static_assert(p.command == 0xfe && p.checksum == 0xa9);
static_assert(encode(0x010203, gesture(Key::POSITION_2).command).checksum == 0x92);
static_assert(encode(0xffffff, 0xff).checksum == 0xa1);

constexpr bool test_learning() {
  Learner l;
  constexpr auto first = encode(0x010203, 0x7f);
  constexpr auto second = encode(0x121314, 0x7f);
  auto bad = first;
  ++bad.checksum;
  if (l.observe(first, 0) || l.observe(bad, 20000)) return false;
  bad = first;
  bad.header = 0;
  if (l.observe(bad, 30000) || l.observe(first, 600000)) return false;
  if (l.observe(second, 630000) || l.observe(second, 630001)) return false;
  if (!l.observe(second, 670000) || l.id() != 0x121314) return false;
  if (l.observe(encode(0x121314, 0xfe), 690000) || l.observe(encode(0x121314, 0xff), 720000))
    return false;
  return !l.observe(first, UINT32_MAX - 10000) && l.observe(first, 15000);
}
static_assert(test_learning());

constexpr unsigned presses(Gesture g) {
  uint32_t t = 0;
  unsigned n = 0;
  while (t < g.duration_us) {
    auto next = g.next(n++, t);
    if (next <= t || next - t < 10000 || next - t > 50000 || next > g.duration_us) return 0;
    t = next;
  }
  return n;
}
constexpr auto tap = gesture(Key::POSITION_1);
static_assert(presses(tap) == 3 && tap.duration_us == 72756);
static_assert(tap.duration_us + (RELEASE_FRAMES - 1) * RELEASE_US == 118686);
static_assert(gesture(Key::MEM1).command == tap.command && gesture(Key::MEM2).command == 0xe7);
static_assert(gesture(Key::MEM2).duration_us == 2150000 && presses(gesture(Key::MEM1)) > 65);
static_assert(gesture(Key::LEARN_REMOTE).duration_us == 0);
static_assert(gesture(Key::DOWN).duration_us == 240000 && gesture(Key::DOWN).command == 0xfd);
static_assert(gesture(Key::LEFT).command == 0xfc && gesture(Key::RIGHT).command == 0xf3);
static_assert(gesture(Key::OK).command == 0xf9 && gesture(Key::SET).command == 0x7f);
static_assert(gesture(Key::OK, 5000).duration_us == tap.duration_us);
static_assert(gesture(Key::UP, 3000).duration_us == 3000000 && gesture(Key::UP).command == 0xfb);
static_assert(presses(gesture(Key::UP, 100)) > 0 && presses(gesture(Key::DOWN, 30000)) > 900);
static_assert(valid_hold(Key::UP, 100) && valid_hold(Key::DOWN, 30000));
static_assert(!valid_hold(Key::UP, 0) && !valid_hold(Key::DOWN, 30001));
static_assert(!valid_hold(Key::OK, 5000) && !valid_hold(Key::SET, 2000));
