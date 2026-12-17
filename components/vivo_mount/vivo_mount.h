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
  void set_pins(int sck, int mosi, int cs, int rst, int miso, int busy, int dio1) {
    io_ = {gpio_num_t(sck),  gpio_num_t(mosi), gpio_num_t(cs),  gpio_num_t(rst),
           gpio_num_t(miso), gpio_num_t(busy), gpio_num_t(dio1)};
  }
  void set_remote_id(uint32_t id) { remote_id_ = id; }
  void set_status_sensor(text_sensor::TextSensor* sensor) { status_ = sensor; }
  void setup() override {
    // A fixed ID bypasses preferences and leaves a previously learned ID intact.
    if (remote_id_ == UINT32_MAX) {
      pref_ = global_preferences->make_preference<uint32_t>(0x56495631);
      uint32_t stored;
      if (pref_.load(&stored) && (stored >> 24) == 1) remote_id_ = stored & 0xffffff;
    }
    if (!io_.setup() || xTaskCreate(worker, "vivo", 4096, this, 4, &task_) != pdPASS) {
      mark_failed();
      report("Setup failed");
      return;
    }
    report(remote_id_ == UINT32_MAX ? "No remote" : "Ready");
  }
  void hold(Key key, uint32_t ms) {
    if (valid_hold(key, ms)) press(key, ms);
  }
  void release() { released_ = true; }
  void press(Key key, uint32_t ms = 0) {
    if (ms && !valid_hold(key, ms)) return;
    if (!task_ || stopping_ || busy_) return;
    if (key != Key::LEARN_REMOTE && remote_id_ == UINT32_MAX) {
      report("Learn a remote first");
      return;
    }
    released_ = false;
    busy_ = true;
    xTaskNotify(task_, (ms << 8) | static_cast<uint32_t>(key), eSetValueWithOverwrite);
    if (key == Key::LEARN_REMOTE) report("Listening");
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
  std::atomic<bool> stopping_{false}, released_{false};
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
      const auto key = static_cast<Key>(request & 255);
      Result result;
      if (key == Key::LEARN_REMOTE)
        result = self.learn(radio);
      else
        result = self.send_key(radio, key, request >> 8) ? Result::SENT : Result::ERROR;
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

  bool send_key(Radio& radio, Key key, uint32_t ms) {
    if (saves_position(key)) {
      ms = SAVE_MS;
      key = air_key(key);
    }
    if (radio.begin() != Error::None) return false;
    const auto start = io_.now();
    uint32_t deadline = start;
    unsigned presses = 0, releases = 0;
    const bool directional = direction(key);
    while (releases < RELEASE_FRAMES) {
      int32_t remaining;
      while ((remaining = int32_t(deadline - io_.now())) > 0) {
        if (!releases && directional && released_) break;
        if (remaining > int32_t(1000000 / configTICK_RATE_HZ + 500))
          vTaskDelay(1);
        else
          io_.wait(15);
      }
      if (stopping_) return false;
      const bool cancelled = directional && released_;
      if (cancelled && !presses) return false;
      if (remaining < -1500 && !directional) return false;
      const auto elapsed = deadline - start;
      const bool expired = ms ? elapsed >= ms * 1000 || io_.now() - start >= ms * 1000
                              : presses >= press_frames(key);
      if (releases || expired || cancelled || remaining < -1500) {
        if (remaining > 0 || remaining < -1500) deadline = io_.now();
        if (radio.transmit(encode(remote_id_, 0xff)) != Error::None) return false;
        ++releases;
        deadline += 4593;
      } else {
        if (radio.transmit(encode(remote_id_, static_cast<uint8_t>(key))) != Error::None)
          return false;
        deadline += ms ? hold_interval(presses, ms * 1000 - elapsed) : repeat_us(presses);
        ++presses;
      }
    }
    return true;
  }
};

class Control : public button::Button {
 public:
  Control(Mount* mount, Key key, uint32_t ms) : mount_(mount), key_(key), ms_(ms) {}

 protected:
  void press_action() override { mount_->press(key_, ms_); }
  Mount* mount_;
  Key key_;
  uint32_t ms_;
};
}  // namespace esphome::vivo_mount
