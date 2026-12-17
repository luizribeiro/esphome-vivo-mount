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
  void set_last_command(text_sensor::TextSensor* sensor) { last_ = sensor; }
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
    if (key == Key::FORGET_REMOTE) {
      busy_ = true;
      store_remote(UINT32_MAX);
      busy_ = false;
      return;
    }
    if (key != Key::LEARN_REMOTE && remote_id_ == UINT32_MAX) {
      report("Learn a remote first");
      return;
    }
    active_ = key;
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
      store_remote(candidate_);
    } else if (result == Result::TIMEOUT) {
      report("Learning timed out");
    } else if (result == Result::SENT) {
      if (last_) last_->publish_state(command_name(active_));
      report("Sent");
    } else {
      report("Radio error");
    }
    busy_ = false;
  }

 private:
  enum class Result { PENDING, LEARNED, TIMEOUT, SENT, ERROR };
  Board io_;
  ESPPreferenceObject pref_;
  text_sensor::TextSensor *status_ = nullptr, *last_ = nullptr;
  Key active_ = Key::LEARN_REMOTE;
  uint32_t remote_id_ = UINT32_MAX, candidate_ = UINT32_MAX;
  TaskHandle_t task_ = nullptr;
  bool busy_ = false;
  std::atomic<bool> stopping_{false}, released_{false};
  std::atomic<Result> result_{Result::PENDING};

  void store_remote(uint32_t id) {
    // Zero has no format marker and cannot load as a valid learned ID.
    const uint32_t stored = id == UINT32_MAX ? 0 : 0x01000000 | id;
    if (id != remote_id_ && (!pref_.save(&stored) || !global_preferences->sync())) {
      report("Save failed");
      return;
    }
    candidate_ = remote_id_ = id;
    report(id == UINT32_MAX ? "No remote" : "Remote learned");
  }
  static const char* command_name(Key key) {
    switch (key) {
      case Key::UP:
        return "Up";
      case Key::DOWN:
        return "Down";
      case Key::LEFT:
        return "Left";
      case Key::RIGHT:
        return "Right";
      case Key::POSITION_1:
        return "Position 1";
      case Key::POSITION_2:
        return "Position 2";
      case Key::MEM1:
        return "MEM1";
      case Key::MEM2:
        return "MEM2";
      case Key::SET:
        return "SET";
      case Key::OK:
        return "OK";
      default:
        return "";
    }
  }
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

  void wait_until(uint32_t deadline, bool interruptible) {
    int32_t remaining;
    while ((remaining = int32_t(deadline - io_.now())) > 0 && !stopping_ &&
           !(interruptible && released_)) {
      if (remaining > int32_t(1000000 / configTICK_RATE_HZ + 500))
        vTaskDelay(1);
      else
        io_.wait(15);
    }
  }
  bool send_key(Radio& radio, Key key, uint32_t ms) {
    if (radio.begin() != Error::None) return false;
    const Gesture g = gesture(key, ms);
    const auto start = io_.now();
    uint32_t elapsed = 0;
    unsigned count = 0;
    bool late = false;
    while (elapsed < g.duration_us) {
      if (stopping_ || (direction(key) && released_)) break;
      // Never catch up by sending a burst of delayed commands.
      if (io_.now() - start > elapsed + 1500) {
        late = true;
        break;
      }
      if (radio.transmit(encode(remote_id_, g.command)) != Error::None) return false;
      elapsed = g.next(count++, elapsed);
      wait_until(start + elapsed, direction(key));
    }
    if (!count || stopping_) return false;
    // End even an interrupted gesture with the handheld release sequence.
    auto deadline = io_.now();
    for (unsigned i = 0; i < RELEASE_FRAMES; ++i) {
      wait_until(deadline, false);
      if (stopping_ || radio.transmit(encode(remote_id_, 0xff)) != Error::None) return false;
      deadline += RELEASE_US;
    }
    return !late;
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
