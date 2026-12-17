#include "components/vivo_mount/protocol.h"
using namespace esphome::vivo_mount;

// Synthetic input. No captured IDs or hardware required.
constexpr auto p = encode(0x010203, command_for(Key::POSITION_1, 0));
static_assert(p.header == 0xa5 && p.high == 1 && p.middle == 2 && p.low == 3);
static_assert(p.command == 0xfe && p.checksum == 0xa9);
static_assert(encode(0x010203, command_for(Key::POSITION_2, 2)).checksum == 0x92);
static_assert(encode(0xffffff, 0xff).checksum == 0xa1);
constexpr bool cadence() {
  unsigned elapsed = 0;
  for (unsigned i = 0; i < 14; ++i) {
    if (command_for(Key::POSITION_1, i) != (i < 3 ? 0xfe : 0xff)) return false;
    if (command_for(Key::POSITION_2, i) != (i < 3 ? 0xe7 : 0xff)) return false;
    if (i + 1 < 14) elapsed += spacing_us(Key::POSITION_1, i);
  }
  return elapsed == 118686;
}
static_assert(cadence());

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

static_assert(press_frames(Key::LEARN_REMOTE) == 0);
static_assert(RELEASE_FRAMES == 11);
static_assert(command_for(Key::UP, 7) == 0xfb && command_for(Key::UP, 8) == 0xff);
static_assert(command_for(Key::DOWN, 0) == 0xfd);
static_assert(command_for(Key::LEFT, 0) == 0xfc);
static_assert(command_for(Key::RIGHT, 0) == 0xf3);
static_assert(command_for(Key::OK, 2) == 0xf9 && command_for(Key::OK, 3) == 0xff);
static_assert(command_for(Key::SET, 0) == 0x7f);

constexpr bool test_hold(uint32_t ms) {
  uint32_t elapsed = 0;
  for (unsigned i = 0; i < 1600 && elapsed < ms * 1000; ++i) {
    auto gap = hold_interval(i, ms * 1000 - elapsed);
    if (gap < 10000 || gap > 50000) return false;
    elapsed += gap;
  }
  return elapsed == ms * 1000;
}
static_assert(test_hold(100) && test_hold(2000) && test_hold(3000) && test_hold(30000));
static_assert(valid_hold(Key::UP, 100) && valid_hold(Key::DOWN, 30000));
static_assert(!valid_hold(Key::UP, 0) && !valid_hold(Key::DOWN, 30001));
static_assert(!valid_hold(Key::OK, 5000) && !valid_hold(Key::SET, 2000));

static_assert(command_for(Key::MEM1, 0) == 0xfe && command_for(Key::MEM2, 0) == 0xe7);
static_assert(saves_position(Key::MEM1) && saves_position(Key::MEM2));
static_assert(!saves_position(Key::POSITION_1) && !saves_position(Key::POSITION_2));
static_assert(SAVE_MS > 2000 && test_hold(SAVE_MS));
