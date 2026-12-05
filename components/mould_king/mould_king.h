#pragma once

#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/defines.h"

#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

#include "bt_host.h"
#include "mapper.h"
#include "mk_telegram.h"

namespace esphome {
namespace mould_king {

// Core types live in ::mkcore (host-testable, no ESPHome deps); re-export the ones
// referenced from generated code.
using mkcore::AdvFrame;
using mkcore::BtHostConfig;
using mkcore::ButtonMode;
using mkcore::MAX_FRAMES;
using mkcore::MAX_PADS;
using mkcore::Mapper;
using mkcore::MkAddress;
using mkcore::OUTPUTS_PER_HUB;
using mkcore::PadButton;
using mkcore::PadInput;
using mkcore::PadState;
using mkcore::Rule;

enum class HubType : uint8_t { MK4, MK6 };
enum class HubAddress : uint8_t { A7BA7, AE18 };

class MkHub {
 public:
  MkHub(HubType type, uint8_t index, HubAddress address, const char *name)
      : type_(type), index_(index), address_(address), name_(name) {}

  HubType get_type() const { return this->type_; }
  uint8_t get_index() const { return this->index_; }
  HubAddress get_address() const { return this->address_; }
  const MkAddress &get_mk_address() const {
    return this->address_ == HubAddress::AE18 ? mkcore::MK_ADDRESS_AE18 : mkcore::MK_ADDRESS_7BA7;
  }
  const char *get_name() const { return this->name_; }
  uint8_t num_outputs() const { return this->type_ == HubType::MK6 ? 6 : 4; }

  uint16_t slot{0};                    // position in MouldKingComponent::hubs_
  float ha_value[OUTPUTS_PER_HUB]{};   // set from Home Assistant number entities
  float value[OUTPUTS_PER_HUB]{};      // what is being sent
#ifdef USE_NUMBER
  number::Number *numbers[OUTPUTS_PER_HUB]{};
#endif
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *status_text{nullptr};
#endif

 protected:
  HubType type_;
  uint8_t index_;
  HubAddress address_;
  const char *name_;
};

class MouldKingComponent : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  // Config
  void set_max_pads(uint8_t n) { this->max_pads_ = n; }
  void set_rotation_interval(uint32_t ms) { this->rotation_interval_ = ms; }
  void set_failsafe_timeout(uint32_t ms) { this->failsafe_timeout_ = ms; }
  void set_advertising_interval(uint32_t ms) { this->adv_interval_ = ms; }
  void set_connect_quiet_time(uint32_t ms) { this->connect_quiet_ = ms; }
  void set_tx_power_level(uint8_t lvl) { this->tx_power_level_ = lvl; }
  void set_connect_exclusive(bool v) { this->connect_exclusive_ = v; }
  void set_connect_duration(uint32_t ms) { this->connect_duration_ = ms; }
  void set_allow_new_pads(bool v) { this->allow_new_pads_ = v; }
  void set_debug_inputs(bool v) { this->debug_inputs_ = v; }
  void set_emergency_stop_button(PadButton b) { this->estop_button_ = b; }
  void add_connect_combo_button(PadButton b) { this->connect_combo_.push_back(b); }
  void add_hub(MkHub *hub);
  void add_axis_rule(uint8_t pad, MkHub *hub, uint8_t output, PadInput input, bool invert, float deadzone,
                     float scale, float expo);
  void add_button_rule(uint8_t pad, MkHub *hub, uint8_t output, PadButton forward, PadButton reverse,
                       ButtonMode mode, bool invert, float speed, float step);

  // Runtime control (Home Assistant entities, lambdas)
  void set_enabled(bool enabled);
  bool is_enabled() const { return this->enabled_; }
  void set_pairing(bool allow);
  bool is_pairing() const { return this->allow_new_pads_; }
  void emergency_stop();
  void connect_hubs();  // broadcast connect/bind telegrams for connect_duration
  void forget_pads();
  void set_output(MkHub *hub, uint8_t output, float value);  // -1..1, HA manual control

  // Entity registration
#ifdef USE_BINARY_SENSOR
  void set_pad_connected_sensor(uint8_t pad, binary_sensor::BinarySensor *s) { this->pad_connected_[pad] = s; }
#endif
#ifdef USE_SENSOR
  void set_pad_battery_sensor(uint8_t pad, sensor::Sensor *s) { this->pad_battery_[pad] = s; }
#endif
#ifdef USE_NUMBER
  void register_output_number(MkHub *hub, uint8_t output, number::Number *n) { hub->numbers[output] = n; }
#endif
#ifdef USE_TEXT_SENSOR
  void set_status_text_sensor(text_sensor::TextSensor *s) { this->status_text_ = s; }
  void set_pad_text_sensor(uint8_t pad, text_sensor::TextSensor *s) { this->pad_text_[pad] = s; }
  void set_hub_text_sensor(MkHub *hub, text_sensor::TextSensor *s) { hub->status_text = s; }
#endif
#ifdef USE_SWITCH
  void set_enable_switch(switch_::Switch *s) { this->enable_switch_ = s; }
  void set_pairing_switch(switch_::Switch *s) { this->pairing_switch_ = s; }
#endif

 protected:
  size_t build_frames_(AdvFrame *frames, bool connect, bool stop);
  void update_pad_entities_(uint8_t pad, const PadState &s, bool alive);
  void debug_log_inputs_(uint8_t pad, const PadState &s, uint32_t now);
  void log_connect_telegrams_();
  void update_text_sensors_(uint32_t now, bool connecting);

  uint8_t max_pads_{2};
  uint32_t rotation_interval_{25};
  uint32_t failsafe_timeout_{500};
  uint32_t adv_interval_{20};
  uint32_t connect_quiet_{2000};
  uint8_t tx_power_level_{7};
  bool connect_exclusive_{false};
  uint32_t connect_duration_{10000};
  bool allow_new_pads_{true};
  bool debug_inputs_{false};
  // debug_inputs: last logged (quantized) input signature and time per pad
  uint32_t dbg_last_sig_[MAX_PADS]{};
  uint32_t dbg_last_ms_[MAX_PADS]{};
  bool enabled_{true};
  PadButton estop_button_{PadButton::NONE};
  std::vector<PadButton> connect_combo_;

  std::vector<MkHub *> hubs_;
  Mapper mapper_;
  std::vector<float> targets_;

  PadState pads_[MAX_PADS];
  bool alive_[MAX_PADS]{};
  bool prev_alive_[MAX_PADS]{};
  bool prev_estop_[MAX_PADS]{};
  bool prev_combo_[MAX_PADS]{};
  uint8_t last_battery_[MAX_PADS]{255, 255, 255, 255};
  uint32_t connect_until_{0};
  bool started_{false};

#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *pad_connected_[MAX_PADS]{};
#endif
#ifdef USE_SENSOR
  sensor::Sensor *pad_battery_[MAX_PADS]{};
#endif
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *status_text_{nullptr};
  text_sensor::TextSensor *pad_text_[MAX_PADS]{};
  uint32_t last_text_ms_{0};
#endif
#ifdef USE_SWITCH
  switch_::Switch *enable_switch_{nullptr};
  switch_::Switch *pairing_switch_{nullptr};
#endif
};

}  // namespace mould_king
}  // namespace esphome
