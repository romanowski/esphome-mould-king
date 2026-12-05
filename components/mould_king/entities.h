#pragma once

#include "mould_king.h"

namespace esphome {
namespace mould_king {

#ifdef USE_NUMBER
// Manual control of one hub output from Home Assistant (-100..100 %).
// Pad input on the same output takes precedence while it is non-zero.
class MkOutputNumber : public number::Number, public Parented<MouldKingComponent> {
 public:
  void set_target(MkHub *hub, uint8_t output) {
    this->hub_ = hub;
    this->output_ = output;
  }

 protected:
  void control(float value) override {
    this->parent_->set_output(this->hub_, this->output_, value / 100.0f);
    this->publish_state(value);
  }
  MkHub *hub_{nullptr};
  uint8_t output_{0};
};
#endif

#ifdef USE_SWITCH
class MkEnableSwitch : public switch_::Switch, public Parented<MouldKingComponent> {
 protected:
  void write_state(bool state) override { this->parent_->set_enabled(state); }
};

class MkPairingSwitch : public switch_::Switch, public Parented<MouldKingComponent> {
 protected:
  void write_state(bool state) override { this->parent_->set_pairing(state); }
};
#endif

#ifdef USE_BUTTON
class MkConnectButton : public button::Button, public Parented<MouldKingComponent> {
 protected:
  void press_action() override { this->parent_->connect_hubs(); }
};

class MkStopButton : public button::Button, public Parented<MouldKingComponent> {
 protected:
  void press_action() override { this->parent_->emergency_stop(); }
};

class MkForgetPadsButton : public button::Button, public Parented<MouldKingComponent> {
 protected:
  void press_action() override { this->parent_->forget_pads(); }
};
#endif

}  // namespace mould_king
}  // namespace esphome
