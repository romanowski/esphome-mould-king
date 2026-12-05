// Gamepad -> hub output mapping. Pure C++ (no ESP/ESPHome/Bluepad32 dependencies)
// so it can be unit-tested on the host.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mkcore {

static constexpr size_t MAX_PADS = 4;
static constexpr size_t OUTPUTS_PER_HUB = 6;

enum class PadInput : uint8_t {
  LEFT_X,
  LEFT_Y,  // stick up = +1
  RIGHT_X,
  RIGHT_Y,  // stick up = +1
  L2,       // 0..1
  R2,       // 0..1
  R2_L2,    // R2 forward, L2 reverse
  DPAD_X,   // right = +1
  DPAD_Y,   // up = +1
};

// Bit positions inside PadState::buttons.
enum class PadButton : uint8_t {
  CROSS = 0,
  CIRCLE,
  SQUARE,
  TRIANGLE,
  L1,
  R1,
  L2,
  R2,
  L3,
  R3,
  SHARE,
  OPTIONS,
  PS_HOME,  // "PS" collides with an Xtensa register macro
  TOUCHPAD,
  DPAD_UP,
  DPAD_DOWN,
  DPAD_LEFT,
  DPAD_RIGHT,
  NONE = 0xFF,
};

enum class ButtonMode : uint8_t {
  MOMENTARY,  // output = speed while held
  LATCH,      // press toggles between 0 and +/-speed
  STEP,       // each press adds/subtracts `step`, clamped to +/-speed; both = stop
};

struct PadState {
  bool connected{false};
  uint32_t last_update_ms{0};
  int32_t axis_x{0}, axis_y{0}, axis_rx{0}, axis_ry{0};  // -512..511 (Bluepad32), y down = +
  int32_t brake{0}, throttle{0};                          // 0..1023
  uint32_t buttons{0};                                    // bitmask of PadButton
  uint8_t battery{255};                                   // 0..254, 255 = unknown

  bool pressed(PadButton b) const {
    return b != PadButton::NONE && (buttons & (1u << static_cast<uint8_t>(b))) != 0;
  }
};

struct Rule {
  uint8_t pad{0};
  uint16_t target{0};  // hub_slot * OUTPUTS_PER_HUB + output
  bool is_axis{true};
  bool invert{false};
  // axis
  PadInput input{PadInput::LEFT_Y};
  float deadzone{0.08f};
  float scale{1.0f};
  float expo{0.0f};
  // buttons
  PadButton forward{PadButton::NONE};
  PadButton reverse{PadButton::NONE};
  ButtonMode mode{ButtonMode::MOMENTARY};
  float speed{1.0f};
  float step{0.25f};
  // runtime state
  float latched{0.0f};
  bool prev_forward{false};
  bool prev_reverse{false};
};

float read_axis(const PadState &pad, PadInput input);
float shape_axis(float v, float deadzone, float scale, float expo);

class Mapper {
 public:
  void add_rule(const Rule &r) { this->rules_.push_back(r); }
  const std::vector<Rule> &rules() const { return this->rules_; }

  // Evaluates all rules. `alive[p]` tells whether pad p is connected and fresh;
  // rules of dead pads are reset. Writes num_targets values into `out` (-1..1)
  // and whether any rule actively drives each target into `active`.
  void evaluate(const PadState pads[MAX_PADS], const bool alive[MAX_PADS], float *out, bool *active,
                size_t num_targets);

  // Clears latched/step state (emergency stop).
  void reset();
  void reset_pad(uint8_t pad);

 protected:
  std::vector<Rule> rules_;
};

}  // namespace mkcore
