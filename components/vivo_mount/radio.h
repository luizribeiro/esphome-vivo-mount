#pragma once
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "protocol.h"

namespace esphome::vivo_mount {
struct Board {
  gpio_num_t sck, mosi, cs, rst, miso, busy_pin, dio1;
  bool setup() {
    gpio_config_t cfg{};
    cfg.mode = GPIO_MODE_OUTPUT;
    cfg.pin_bit_mask = (1ULL << sck) | (1ULL << mosi) | (1ULL << cs) | (1ULL << rst);
    if (gpio_config(&cfg) != ESP_OK) return false;
    reset(true);
    select(false);
    gpio_set_level(sck, 0);
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pin_bit_mask = (1ULL << miso) | (1ULL << dio1) | (1ULL << busy_pin);
    return gpio_config(&cfg) == ESP_OK;
  }
  uint32_t now() { return uint32_t(esp_timer_get_time()); }
  void wait(unsigned us) { esp_rom_delay_us(us); }
  bool busy() { return gpio_get_level(busy_pin); }
  bool done() { return gpio_get_level(dio1); }
  void reset(bool active) { gpio_set_level(rst, !active); }
  void select(bool active) {
    gpio_set_level(cs, !active);
    wait(1);
  }
  uint8_t transfer(uint8_t b) {
    uint8_t in = 0;
    for (int i = 7; i >= 0; i--) {
      gpio_set_level(mosi, (b >> i) & 1);
      wait(1);
      gpio_set_level(sck, 1);
      wait(1);
      in = (in << 1) | gpio_get_level(miso);
      gpio_set_level(sck, 0);
    }
    return in;
  }
};

enum class Error {
  None,
  Invalid,
  Busy,
  StaleIRQ,
  Timeout,
  Readback,
  Late,
  Cancelled,
  NoRemote,
  Pending
};
constexpr const char* error_message(Error e) {
  switch (e) {
    case Error::Invalid:
      return "Bad packet";
    case Error::Busy:
      return "BUSY timeout";
    case Error::StaleIRQ:
      return "Stale IRQ";
    case Error::Timeout:
      return "TX timeout";
    case Error::Readback:
      return "SPI mismatch";
    case Error::Late:
      return "Timing error";
    case Error::Cancelled:
      return "Cancelled";
    case Error::NoRemote:
      return "Learning timed out";
    default:
      return "Radio error";
  }
}
// One SPI owner. IO supplies bounded GPIO operations, microsecond delay and
// clock.
class Radio {
  Board& io;
  bool armed = false;
  bool ready() {
    const uint32_t start = io.now();
    while (io.busy())
      if (uint32_t(io.now() - start) >= 5000) return false;
    return true;
  }
  template <typename... Args>
  bool send(Args... args) {
    const uint8_t bytes[] = {uint8_t(args)...};
    if (!ready()) return false;
    io.select(true);
    for (auto b : bytes) io.transfer(b);
    io.select(false);
    io.wait(10);
    return ready();
  }
  Error fault(Error e) {
    armed = false;
    io.reset(true);
    return e;
  }

 public:
  explicit Radio(Board& backend) : io(backend) {}
  Error begin(bool receiving = false) {
    constexpr uint8_t b[] = {0xaa, 0x46, 0xb2, 0x2a, 0x31};
    constexpr uint8_t index = 2, shaping = 0x10, ramp = 0;
    armed = false;
    io.reset(true);
    io.wait(10000);
    io.reset(false);
    io.wait(30000);
    constexpr uint32_t f = (uint64_t(2499936) << 18) / 52000;
    // GFSK 1 Mbps, h=0.75, BT=1, six payload bytes, no CRC or whitening.
    const uint8_t irq = receiving ? 2 : 1;
    if (!send(0x80, 0) || !send(0x8a, 0) || !send(0x86, f >> 16, f >> 8, f) || !send(0x8f, 0, 0) ||
        !send(0x8b, 0x4c, index, shaping) ||
        // On receive, AA is the preamble and the remaining four bytes are sync.
        !send(0x8c, receiving ? 0x10 : 0, receiving ? 6 : 8, 16, 0, 6, 0, 8) ||
        !send(0x18, 9, 0xce, b[0], b[1], b[2], b[3], b[4]) ||
        !send(0x8e, 0, ramp) ||  // -18 dBm, never use PA board
        !send(0x8d, 0, irq, 0, irq, 0, 0, 0, 0))
      return fault(Error::Busy);
    io.select(true);
    io.transfer(0x19);
    io.transfer(9);
    io.transfer(0xce);
    io.transfer(0);
    bool match = true;
    for (int i = 0; i < 5; i++)
      if (io.transfer(0) != b[i]) match = false;
    io.select(false);
    io.wait(10);
    if (!match) return fault(Error::Readback);
    if (receiving) {
      // Map RxDone to DIO1 and stay in continuous RX until stop().
      if (!send(0x97, 255, 255) || !send(0x82, 0, 255, 255)) return fault(Error::Busy);
    } else {
      armed = true;
    }
    return Error::None;
  }

  Error receive(Payload& p) {
    if (!ready()) return fault(Error::Busy);
    io.select(true);
    io.transfer(0x17);  // GetRxBufferStatus
    io.transfer(0);
    const uint8_t length = io.transfer(0);
    const uint8_t offset = io.transfer(0);
    io.select(false);
    io.wait(10);
    if (!ready()) return fault(Error::Busy);
    io.select(true);
    io.transfer(0x1b);  // ReadBuffer
    io.transfer(offset);
    io.transfer(0);
    uint8_t data[6];
    for (auto& byte : data) byte = io.transfer(0);
    io.select(false);
    io.wait(10);
    if (!send(0x97, 255, 255)) return fault(Error::Busy);
    if (length != 6) return Error::Invalid;
    p = {data[0], data[1], data[2], data[3], data[4], data[5]};
    return Error::None;
  }

  Error transmit(Payload p) {
    if (!armed) return fault(Error::Invalid);
    if (!send(0x1a, 0, p.header, p.high, p.middle, p.low, p.command, p.checksum) ||
        !send(0x97, 255, 255))
      return fault(Error::Busy);
    if (io.done()) return fault(Error::StaleIRQ);
    if (!send(0x83, 0, 0, 0)) return fault(Error::Busy);
    const uint32_t start = io.now();
    while (!io.done())
      if (uint32_t(io.now() - start) >= 3000) return fault(Error::Timeout);
    return Error::None;
  }

  void stop() {
    armed = false;
    io.reset(true);
  }
};
}  // namespace esphome::vivo_mount
