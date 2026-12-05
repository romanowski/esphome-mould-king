#include "mould_king.h"

#include <cmath>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace mould_king {

static const char *const TAG = "mould_king";

using namespace mkcore;  // NOLINT (telegram builders, bt_host API)

void MouldKingComponent::add_hub(MkHub *hub) {
  hub->slot = (uint16_t) this->hubs_.size();
  this->hubs_.push_back(hub);
}

void MouldKingComponent::add_axis_rule(uint8_t pad, MkHub *hub, uint8_t output, PadInput input, bool invert,
                                       float deadzone, float scale, float expo) {
  Rule r;
  r.pad = pad;
  r.target = (uint16_t) (hub->slot * OUTPUTS_PER_HUB + output);
  r.is_axis = true;
  r.input = input;
  r.invert = invert;
  r.deadzone = deadzone;
  r.scale = scale;
  r.expo = expo;
  this->mapper_.add_rule(r);
}

void MouldKingComponent::add_button_rule(uint8_t pad, MkHub *hub, uint8_t output, PadButton forward,
                                         PadButton reverse, ButtonMode mode, bool invert, float speed, float step) {
  Rule r;
  r.pad = pad;
  r.target = (uint16_t) (hub->slot * OUTPUTS_PER_HUB + output);
  r.is_axis = false;
  r.forward = forward;
  r.reverse = reverse;
  r.mode = mode;
  r.invert = invert;
  r.speed = speed;
  r.step = step;
  this->mapper_.add_rule(r);
}

void MouldKingComponent::setup() {
  this->targets_.assign(this->hubs_.size() * OUTPUTS_PER_HUB, 0.0f);

  AdvFrame stop[MAX_FRAMES];
  size_t n = this->build_frames_(stop, false, true);
  bt_host_set_stop_frames(stop, n);
  bt_host_set_frames(stop, n);

  BtHostConfig cfg;
  cfg.max_pads = this->max_pads_;
  cfg.rotation_interval_ms = this->rotation_interval_;
  cfg.failsafe_timeout_ms = this->failsafe_timeout_;
  cfg.allow_new_pads = this->allow_new_pads_;
  cfg.adv_interval_ms = this->adv_interval_;
  cfg.connect_quiet_ms = this->connect_quiet_;
  cfg.adv_tx_power_level = this->tx_power_level_;
  bt_host_start(cfg);

  // Bind hubs that were switched on together with the bridge.
  ESP_LOGI(TAG, "Broadcasting connect telegrams for %ums after boot", (unsigned) this->connect_duration_);
  this->log_connect_telegrams_();
  this->connect_until_ = millis() + this->connect_duration_;
  this->started_ = true;

#ifdef USE_SWITCH
  if (this->enable_switch_ != nullptr)
    this->enable_switch_->publish_state(this->enabled_);
  if (this->pairing_switch_ != nullptr)
    this->pairing_switch_->publish_state(this->allow_new_pads_);
#endif
}

void MouldKingComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Mould King bridge:");
  ESP_LOGCONFIG(TAG, "  Max pads: %u", this->max_pads_);
  ESP_LOGCONFIG(TAG, "  Rotation interval: %ums, advertising interval: %ums, failsafe: %ums",
                (unsigned) this->rotation_interval_, (unsigned) this->adv_interval_,
                (unsigned) this->failsafe_timeout_);
  ESP_LOGCONFIG(TAG, "  Connect quiet time: %ums", (unsigned) this->connect_quiet_);
  for (auto *h : this->hubs_) {
    ESP_LOGCONFIG(TAG, "  Hub '%s': %s index %u address %s", h->get_name(),
                  h->get_type() == HubType::MK6 ? "MK6" : "MK4", h->get_index(),
                  h->get_address() == HubAddress::AE18 ? "ae18" : "7ba7");
  }
  ESP_LOGCONFIG(TAG, "  Mappings: %u", (unsigned) this->mapper_.rules().size());
  if (this->debug_inputs_)
    ESP_LOGCONFIG(TAG, "  Debug inputs: ON (pad input changes are logged)");
}

void MouldKingComponent::update_pad_entities_(uint8_t pad, const PadState &s, bool alive) {
  if (alive != this->prev_alive_[pad]) {
    ESP_LOGI(TAG, "Pad %u %s", pad + 1, alive ? "active" : "inactive");
#ifdef USE_BINARY_SENSOR
    if (this->pad_connected_[pad] != nullptr)
      this->pad_connected_[pad]->publish_state(alive);
#endif
  }
#ifdef USE_SENSOR
  if (this->pad_battery_[pad] != nullptr) {
    uint8_t b = s.connected ? s.battery : 255;
    if (b != this->last_battery_[pad]) {
      this->last_battery_[pad] = b;
      this->pad_battery_[pad]->publish_state(b == 255 ? NAN : std::round(b * 100.0f / 254.0f));
    }
  }
#endif
}

void MouldKingComponent::debug_log_inputs_(uint8_t pad, const PadState &s, uint32_t now) {
  static constexpr uint32_t MIN_INTERVAL_MS = 250;
  static const char *const BUTTON_NAMES[] = {"cross",   "circle", "square",   "triangle", "l1",        "r1",
                                             "l2",      "r2",     "l3",       "r3",       "share",     "options",
                                             "ps",      "touchpad", "dpad_up", "dpad_down", "dpad_left", "dpad_right"};
  if ((now - this->dbg_last_ms_[pad]) < MIN_INTERVAL_MS)
    return;
  // Quantize to 0.05 steps so stick noise doesn't spam the log.
  auto q = [](float v) { return (int) std::lround(v * 20.0f); };
  const int lx = q(read_axis(s, PadInput::LEFT_X)), ly = q(read_axis(s, PadInput::LEFT_Y));
  const int rx = q(read_axis(s, PadInput::RIGHT_X)), ry = q(read_axis(s, PadInput::RIGHT_Y));
  const int l2 = q(read_axis(s, PadInput::L2)), r2 = q(read_axis(s, PadInput::R2));
  uint32_t sig = s.buttons;
  for (int v : {lx, ly, rx, ry, l2, r2})
    sig = sig * 31u + (uint32_t) (v + 64);
  if (sig == this->dbg_last_sig_[pad] && this->dbg_last_ms_[pad] != 0)
    return;
  this->dbg_last_sig_[pad] = sig;
  this->dbg_last_ms_[pad] = now;

  std::string buttons;
  for (uint8_t b = 0; b < sizeof(BUTTON_NAMES) / sizeof(BUTTON_NAMES[0]); b++) {
    if (s.buttons & (1u << b)) {
      if (!buttons.empty())
        buttons += ' ';
      buttons += BUTTON_NAMES[b];
    }
  }
  ESP_LOGI(TAG, "Pad %u: left_x %+.2f left_y %+.2f | right_x %+.2f right_y %+.2f | l2 %.2f r2 %.2f | buttons: %s",
           pad + 1, lx / 20.0f, ly / 20.0f, rx / 20.0f, ry / 20.0f, l2 / 20.0f, r2 / 20.0f,
           buttons.empty() ? "-" : buttons.c_str());
}

void MouldKingComponent::loop() {
  const uint32_t now = millis();

  // 1) Pads. Pad timestamps come from the BT host clock; compare against the same clock.
  const uint32_t bt_now = bt_host_now_ms();
  for (uint8_t p = 0; p < MAX_PADS; p++) {
    bt_host_get_pad(p, this->pads_[p]);
    const PadState &s = this->pads_[p];
    const int32_t age = (int32_t) (bt_now - s.last_update_ms);
    this->alive_[p] = p < this->max_pads_ && s.connected && age <= (int32_t) this->failsafe_timeout_;
    if (this->prev_alive_[p] && !this->alive_[p])
      ESP_LOGW(TAG, "Pad %u lost -> its outputs stop", p + 1);
    this->update_pad_entities_(p, s, this->alive_[p]);
    if (this->debug_inputs_ && this->alive_[p])
      this->debug_log_inputs_(p, s, now);
    this->prev_alive_[p] = this->alive_[p];

    // Emergency stop (rising edge).
    const bool estop = this->alive_[p] && s.pressed(this->estop_button_);
    if (estop && !this->prev_estop_[p]) {
      ESP_LOGW(TAG, "Emergency stop from pad %u", p + 1);
      this->emergency_stop();
      bt_host_rumble(p, 400);
    }
    this->prev_estop_[p] = estop;

    // Connect combo (all combo buttons held, rising edge).
    bool combo = this->alive_[p] && !this->connect_combo_.empty();
    for (auto b : this->connect_combo_)
      combo = combo && s.pressed(b);
    if (combo && !this->prev_combo_[p]) {
      ESP_LOGI(TAG, "Connect combo from pad %u", p + 1);
      this->connect_hubs();
      bt_host_rumble(p, 150);
    }
    this->prev_combo_[p] = combo;
  }

  // 2) Mapping
  const size_t nt = this->targets_.size();
  bool active_tmp[MAX_FRAMES * OUTPUTS_PER_HUB];
  this->mapper_.evaluate(this->pads_, this->alive_, this->targets_.data(), active_tmp, nt);

  for (auto *h : this->hubs_) {
    for (uint8_t o = 0; o < OUTPUTS_PER_HUB; o++) {
      const size_t t = h->slot * OUTPUTS_PER_HUB + o;
      float v = 0.0f;
      if (o < h->num_outputs() && this->enabled_)
        v = active_tmp[t] ? this->targets_[t] : h->ha_value[o];
      h->value[o] = v;
    }
  }

  // 3) Frames
  AdvFrame frames[MAX_FRAMES];
  const bool connecting = (int32_t) (this->connect_until_ - now) > 0;
  size_t n = this->build_frames_(frames, connecting, false);
  bt_host_set_frames(frames, n);

#ifdef USE_TEXT_SENSOR
  this->update_text_sensors_(now, connecting);
#endif
}

#ifdef USE_TEXT_SENSOR
static void publish_if_changed(text_sensor::TextSensor *s, const std::string &v) {
  if (s != nullptr && (!s->has_state() || s->get_state() != v))
    s->publish_state(v);
}

void MouldKingComponent::update_text_sensors_(uint32_t now, bool connecting) {
  if ((now - this->last_text_ms_) < 500)
    return;
  this->last_text_ms_ = now;
  char buf[96];
  const unsigned bind_left = connecting ? (unsigned) ((this->connect_until_ - now + 999) / 1000) : 0;

  uint8_t pads_on = 0;
  for (uint8_t p = 0; p < this->max_pads_; p++) {
    const PadState &s = this->pads_[p];
    if (this->alive_[p])
      pads_on++;
    if (!this->alive_[p]) {
      publish_if_changed(this->pad_text_[p], "disconnected");
    } else if (s.battery == 255) {
      publish_if_changed(this->pad_text_[p], "connected");
    } else {
      snprintf(buf, sizeof(buf), "connected, battery %u%%", (unsigned) std::lround(s.battery * 100.0f / 254.0f));
      publish_if_changed(this->pad_text_[p], buf);
    }
  }

  // Hubs are receive-only: this shows what the bridge sends, not hub feedback.
  std::string driving;
  for (auto *h : this->hubs_) {
    std::string st;
    if (connecting) {
      snprintf(buf, sizeof(buf), "binding (%us left)", bind_left);
      st = buf;
    } else if (!this->enabled_) {
      st = "stopped (outputs disabled)";
    } else {
      for (uint8_t o = 0; o < h->num_outputs(); o++) {
        const int pct = (int) std::lround(h->value[o] * 100.0f);
        if (pct == 0)
          continue;
        snprintf(buf, sizeof(buf), "%s%c %+d%%", st.empty() ? "" : "  ", 'A' + o, pct);
        st += buf;
      }
      if (st.empty()) {
        st = "idle";
      } else {
        if (!driving.empty())
          driving += ", ";
        driving += h->get_name();
      }
    }
    publish_if_changed(h->status_text, st);
  }

  std::string status;
  snprintf(buf, sizeof(buf), "Pads %u/%u", pads_on, this->max_pads_);
  status = buf;
  if (connecting) {
    snprintf(buf, sizeof(buf), " | binding hubs (%us)", bind_left);
    status += buf;
  } else if (!this->enabled_) {
    status += " | outputs disabled";
  } else if (!driving.empty()) {
    status += " | driving " + driving;
  } else {
    status += " | idle";
  }
  if (this->allow_new_pads_)
    status += " | pairing on";
  publish_if_changed(this->status_text_, status);
}
#endif

size_t MouldKingComponent::build_frames_(AdvFrame *frames, bool connect, bool stop) {
  size_t n = 0;
  uint8_t raw[MK_MOTION_LEN];

  auto push = [&](const uint8_t *r, size_t len) {
    if (n < MAX_FRAMES && mk_build_adv(r, len, frames[n].data))
      n++;
  };

  // While connecting, connect/bind telegrams are aired together with the motion
  // telegrams (connect_style: interleaved, default) or alone (exclusive).
  const bool connect_only = connect && this->connect_exclusive_;
  // MK4: one telegram per address carries all three slots (12 channels).
  for (HubAddress addr : {HubAddress::A7BA7, HubAddress::AE18}) {
    float ch[MK4_TOTAL_CHANNELS] = {};
    bool any = false;
    const MkAddress *mk_addr = nullptr;
    for (auto *h : this->hubs_) {
      if (h->get_type() != HubType::MK4 || h->get_address() != addr)
        continue;
      any = true;
      mk_addr = &h->get_mk_address();
      for (uint8_t o = 0; o < MK4_SLOT_CHANNELS; o++)
        ch[h->get_index() * MK4_SLOT_CHANNELS + o] = stop ? 0.0f : h->value[o];
    }
    if (!any)
      continue;
    if (connect) {
      mk4_connect(*mk_addr, raw);
      push(raw, MK_CONNECT_LEN);
      if (connect_only)
        continue;
    }
    mk4_motion(*mk_addr, ch, raw);
    push(raw, MK_MOTION_LEN);
  }

  // MK6: one connect per address, one motion telegram per hub.
  if (connect) {
    for (HubAddress addr : {HubAddress::A7BA7, HubAddress::AE18}) {
      for (auto *h : this->hubs_) {
        if (h->get_type() == HubType::MK6 && h->get_address() == addr) {
          mk6_connect(h->get_mk_address(), raw);
          push(raw, MK_CONNECT_LEN);
          break;
        }
      }
    }
    if (connect_only)
      return n;
  }
  for (auto *h : this->hubs_) {
    if (h->get_type() != HubType::MK6)
      continue;
    float ch[MK6_CHANNELS];
    for (uint8_t o = 0; o < MK6_CHANNELS; o++)
      ch[o] = stop ? 0.0f : h->value[o];
    mk6_motion(h->get_mk_address(), h->get_index(), ch, raw);
    push(raw, MK_MOTION_LEN);
  }
  return n;
}

void MouldKingComponent::set_enabled(bool enabled) {
  this->enabled_ = enabled;
  ESP_LOGI(TAG, "Outputs %s", enabled ? "enabled" : "disabled");
  if (!enabled)
    this->emergency_stop();
#ifdef USE_SWITCH
  if (this->enable_switch_ != nullptr)
    this->enable_switch_->publish_state(enabled);
#endif
}

void MouldKingComponent::set_pairing(bool allow) {
  this->allow_new_pads_ = allow;
  bt_host_allow_new_pads(allow);
#ifdef USE_SWITCH
  if (this->pairing_switch_ != nullptr)
    this->pairing_switch_->publish_state(allow);
#endif
}

void MouldKingComponent::emergency_stop() {
  this->mapper_.reset();
  for (auto *h : this->hubs_) {
    for (uint8_t o = 0; o < OUTPUTS_PER_HUB; o++) {
      h->ha_value[o] = 0.0f;
#ifdef USE_NUMBER
      if (h->numbers[o] != nullptr && h->numbers[o]->state != 0.0f)
        h->numbers[o]->publish_state(0.0f);
#endif
    }
  }
}

void MouldKingComponent::connect_hubs() {
  ESP_LOGI(TAG, "Broadcasting connect telegrams for %ums (put the hub in pairing mode: blinking)",
           (unsigned) this->connect_duration_);
  this->log_connect_telegrams_();
  this->connect_until_ = millis() + this->connect_duration_;
}

void MouldKingComponent::log_connect_telegrams_() {
  bool done[2][2] = {};  // [type][address]
  uint8_t raw[MK_CONNECT_LEN];
  for (auto *h : this->hubs_) {
    const int t = h->get_type() == HubType::MK6 ? 1 : 0;
    const int a = h->get_address() == HubAddress::AE18 ? 1 : 0;
    if (done[t][a])
      continue;
    done[t][a] = true;
    if (t == 1)
      mk6_connect(h->get_mk_address(), raw);
    else
      mk4_connect(h->get_mk_address(), raw);
    char hex[MK_CONNECT_LEN * 2 + 1];
    for (size_t i = 0; i < MK_CONNECT_LEN; i++)
      snprintf(hex + 2 * i, 3, "%02x", raw[i]);
    ESP_LOGI(TAG, "  %s connect (address %s): %s", t == 1 ? "MK6" : "MK4", a == 1 ? "ae18" : "7ba7", hex);
  }
}

void MouldKingComponent::forget_pads() { bt_host_forget_pads(); }

void MouldKingComponent::set_output(MkHub *hub, uint8_t output, float value) {
  if (output >= hub->num_outputs())
    return;
  if (value > 1.0f)
    value = 1.0f;
  if (value < -1.0f)
    value = -1.0f;
  hub->ha_value[output] = value;
}

}  // namespace mould_king
}  // namespace esphome
