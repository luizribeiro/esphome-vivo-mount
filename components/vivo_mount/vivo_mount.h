#pragma once
#include <atomic>

#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "radio.h"

namespace esphome::vivo_mount {
class Mount : public Component {
 public:
  void set_status_sensor(text_sensor::TextSensor* sensor) { status_ = sensor; }
  void setup() override {
    // One fixed radio per board. Persist a version marker with the 24-bit value.
    pref_ = global_preferences->make_preference<uint32_t>(0x56495631);
    uint32_t stored;
    if (pref_.load(&stored) && (stored >> 24) == 1) remote_id_ = stored & 0xffffff;
    if (!io_.setup() || xTaskCreate(worker, "vivo", 4096, this, 4, &task_) != pdPASS) {
      mark_failed();
      report("Setup failed");
      return;
    }
    report(remote_id_ == UINT32_MAX ? "No remote" : "Ready");
  }
  void press(unsigned index) {
    if (!task_ || stopping_ || index > 2 || busy_) return;
    if (index != 2 && remote_id_ == UINT32_MAX) {
      report("Learn a remote first");
      return;
    }
    busy_ = true;
    xTaskNotify(task_, index + 1, eSetValueWithOverwrite);
    if (index == 2) report("Listening");
  }
  void on_shutdown() override { stopping_ = true; }
  void loop() override {
    const Result result = result_.exchange(Result::PENDING);
    if (result == Result::PENDING) return;
    // Preferences and entity updates run exclusively on the ESPHome thread.
    if (result == Result::LEARNED) {
      const uint32_t stored = 0x01000000 | candidate_;
      if (candidate_ != remote_id_ && (!pref_.save(&stored) || !global_preferences->sync())) {
        report("Save failed");
      } else {
        remote_id_ = candidate_;
        report("Remote learned");
      }
    } else if (result == Result::TIMEOUT) {
      report("Learning timed out");
    } else {
      report(result == Result::SENT ? "Sent" : "Radio error");
    }
    busy_ = false;
  }

 private:
  enum class Result { PENDING, LEARNED, TIMEOUT, SENT, ERROR };
  Board io_;
  ESPPreferenceObject pref_;
  text_sensor::TextSensor* status_ = nullptr;
  uint32_t remote_id_ = UINT32_MAX, candidate_ = UINT32_MAX;
  TaskHandle_t task_ = nullptr;
  bool busy_ = false;
  std::atomic<bool> stopping_{false};
  std::atomic<Result> result_{Result::PENDING};

  void report(const char* message) {
    ESP_LOGI("vivo_mount", "%s", message);
    if (status_) status_->publish_state(message);
  }
  static void worker(void* arg) {
    auto& self = *static_cast<Mount*>(arg);
    Radio radio(self.io_);
    for (;;) {
      uint32_t request = 0;
      xTaskNotifyWait(0, UINT32_MAX, &request, portMAX_DELAY);
      const auto result = request == 3                   ? self.learn(radio)
                          : self.tap(radio, request - 1) ? Result::SENT
                                                         : Result::ERROR;
      radio.stop();
      self.result_ = result;
    }
  }
  Result learn(Radio& radio) {
    if (radio.begin(true) != Error::None) return Result::ERROR;
    Learner learner;
    const uint32_t start = io_.now();
    while (!stopping_ && io_.now() - start < 20000000u) {
      if (io_.done()) {
        Payload p{};
        auto error = radio.receive(p);
        if (error == Error::None && learner.observe(p, io_.now())) {
          candidate_ = learner.id();
          return Result::LEARNED;
        }
        if (error != Error::None && error != Error::Invalid) return Result::ERROR;
      }
      vTaskDelay(1);
    }
    return Result::TIMEOUT;
  }

  bool tap(Radio& radio, unsigned preset) {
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
      if (radio.transmit(encode(remote_id_, command_for(preset, i))) != Error::None) return false;
      deadline += spacing_us(i);
    }
    return true;
  }
};

class Control : public button::Button {
 public:
  Control(Mount* mount, unsigned preset) : mount_(mount), preset_(preset) {}

 protected:
  void press_action() override { mount_->press(preset_); }
  Mount* mount_;
  unsigned preset_;
};
}  // namespace esphome::vivo_mount
