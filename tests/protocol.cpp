#include "components/vivo_mount/protocol.h"
using namespace esphome::vivo_mount;

// Synthetic input. No captured IDs or hardware required.
constexpr auto p = encode(0x010203, command_for(0, 0));
static_assert(p.header == 0xa5 && p.high == 1 && p.middle == 2 && p.low == 3);
static_assert(p.command == 0xfe && p.checksum == 0xa9);
static_assert(encode(0x010203, command_for(1, 2)).checksum == 0x92);
static_assert(encode(0xffffff, 0xff).checksum == 0xa1);
constexpr bool cadence() {
  unsigned elapsed = 0;
  for (unsigned i = 0; i < FRAMES; ++i) {
    if (command_for(0, i) != (i < 3 ? 0xfe : 0xff)) return false;
    if (command_for(1, i) != (i < 3 ? 0xe7 : 0xff)) return false;
    if (i + 1 < FRAMES) elapsed += spacing_us(i);
  }
  return elapsed == 118686;
}
static_assert(cadence());
