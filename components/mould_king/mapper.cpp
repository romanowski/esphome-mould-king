#include "mapper.h"

#include <algorithm>
#include <cmath>

namespace mkcore {

namespace {

float clamp1(float v) { return std::max(-1.0f, std::min(1.0f, v)); }

float stick(int32_t raw) { return clamp1((float) raw / 512.0f); }

float trigger(int32_t raw) { return std::max(0.0f, std::min(1.0f, (float) raw / 1023.0f)); }

float button_rule(Rule &r, const PadState &pad) {
  const bool fwd = pad.pressed(r.forward);
  const bool rev = pad.pressed(r.reverse);
  const bool fwd_edge = fwd && !r.prev_forward;
  const bool rev_edge = rev && !r.prev_reverse;
  r.prev_forward = fwd;
  r.prev_reverse = rev;

  switch (r.mode) {
    case ButtonMode::MOMENTARY:
      if (fwd == rev)
        return 0.0f;
      return fwd ? r.speed : -r.speed;
    case ButtonMode::LATCH:
      if (fwd_edge)
        r.latched = r.latched > 0 ? 0.0f : r.speed;
      else if (rev_edge)
        r.latched = r.latched < 0 ? 0.0f : -r.speed;
      return r.latched;
    case ButtonMode::STEP:
      if ((fwd_edge && rev) || (rev_edge && fwd)) {
        r.latched = 0.0f;
      } else if (fwd_edge) {
        r.latched = std::min(r.speed, r.latched + r.step);
      } else if (rev_edge) {
        r.latched = std::max(-r.speed, r.latched - r.step);
      }
      // Snap float noise around zero.
      if (std::fabs(r.latched) < 1e-4f)
        r.latched = 0.0f;
      return r.latched;
  }
  return 0.0f;
}

}  // namespace

float read_axis(const PadState &pad, PadInput input) {
  switch (input) {
    case PadInput::LEFT_X:
      return stick(pad.axis_x);
    case PadInput::LEFT_Y:
      return -stick(pad.axis_y);
    case PadInput::RIGHT_X:
      return stick(pad.axis_rx);
    case PadInput::RIGHT_Y:
      return -stick(pad.axis_ry);
    case PadInput::L2:
      return trigger(pad.brake);
    case PadInput::R2:
      return trigger(pad.throttle);
    case PadInput::R2_L2:
      return clamp1(trigger(pad.throttle) - trigger(pad.brake));
    case PadInput::DPAD_X:
      return (pad.pressed(PadButton::DPAD_RIGHT) ? 1.0f : 0.0f) - (pad.pressed(PadButton::DPAD_LEFT) ? 1.0f : 0.0f);
    case PadInput::DPAD_Y:
      return (pad.pressed(PadButton::DPAD_UP) ? 1.0f : 0.0f) - (pad.pressed(PadButton::DPAD_DOWN) ? 1.0f : 0.0f);
  }
  return 0.0f;
}

float shape_axis(float v, float deadzone, float scale, float expo) {
  const float mag = std::fabs(v);
  if (mag <= deadzone)
    return 0.0f;
  float x = deadzone < 1.0f ? (mag - deadzone) / (1.0f - deadzone) : 0.0f;
  x = (1.0f - expo) * x + expo * x * x * x;
  x = std::min(1.0f, x) * scale;
  return v < 0 ? -x : x;
}

void Mapper::evaluate(const PadState pads[MAX_PADS], const bool alive[MAX_PADS], float *out, bool *active,
                      size_t num_targets) {
  for (size_t i = 0; i < num_targets; i++) {
    out[i] = 0.0f;
    active[i] = false;
  }
  for (auto &r : this->rules_) {
    if (r.pad >= MAX_PADS || r.target >= num_targets)
      continue;
    if (!alive[r.pad]) {
      r.latched = 0.0f;
      r.prev_forward = r.prev_reverse = false;
      continue;
    }
    const PadState &pad = pads[r.pad];
    float v = r.is_axis ? shape_axis(read_axis(pad, r.input), r.deadzone, r.scale, r.expo) : button_rule(r, pad);
    if (r.invert)
      v = -v;
    v = clamp1(v);
    if (v != 0.0f) {
      active[r.target] = true;
      if (std::fabs(v) > std::fabs(out[r.target]))
        out[r.target] = v;
    }
  }
}

void Mapper::reset() {
  for (auto &r : this->rules_)
    r.latched = 0.0f;
}

void Mapper::reset_pad(uint8_t pad) {
  for (auto &r : this->rules_)
    if (r.pad == pad)
      r.latched = 0.0f;
}

}  // namespace mkcore
