#pragma once
#include <atomic>
#include "esphome/components/button/button.h"
#include "esphome/core/component.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "radio.h"

namespace esphome::vivo_mount {
class Mount : public Component {
 public:
  void set_remote_id(uint32_t id) { remote_id_ = id; }
  void setup() override {
    if (remote_id_ > 0xffffff) return;
    if (!io_.setup() || xTaskCreate(worker, "vivo", 4096, this, 4, &task_) != pdPASS)
      mark_failed();
  }
  void press(unsigned preset) {
    if (!task_ || preset > 1 || busy_.exchange(true)) return;
    xTaskNotify(task_, preset + 1, eSetValueWithOverwrite);
  }
  void on_shutdown() override { stopping_ = true; }
  void loop() override {
    const int result = result_.exchange(0);
    if (result < 0) status_set_warning();
    if (result > 0) status_clear_warning();
  }

 private:
  Board io_;
  uint32_t remote_id_ = UINT32_MAX;
  TaskHandle_t task_ = nullptr;
  std::atomic<bool> busy_{false}, stopping_{false};
  std::atomic<int> result_{0};

  static void worker(void *arg) {
    auto &self = *static_cast<Mount *>(arg);
    Radio radio(self.io_);
    for (;;) {
      uint32_t request = 0;
      xTaskNotifyWait(0, UINT32_MAX, &request, portMAX_DELAY);
      const bool ok = self.tap(radio, request - 1);
      radio.stop();
      self.result_ = ok ? 1 : -1;
      self.busy_ = false;
    }
  }

  bool tap(Radio &radio, unsigned preset) {
    if (radio.begin() != Error::None) return false;
    uint32_t deadline = io_.now();
    for (unsigned i = 0; i < FRAMES; ++i) {
      int32_t remaining;
      while ((remaining = int32_t(deadline - io_.now())) > 0) {
        if (remaining > int32_t(1000000 / configTICK_RATE_HZ + 500))
          vTaskDelay(1);
        else
          io_.wait(15);
      }
      if (stopping_ || remaining < -1500) return false;
      if (radio.transmit(encode(remote_id_, command_for(preset, i))) != Error::None)
        return false;
      deadline += spacing_us(i);
    }
    return true;
  }
};

class Preset : public button::Button {
 public:
  Preset(Mount *mount, unsigned preset) : mount_(mount), preset_(preset) {}
 protected:
  void press_action() override { mount_->press(preset_); }
  Mount *mount_;
  unsigned preset_;
};
}  // namespace esphome::vivo_mount
