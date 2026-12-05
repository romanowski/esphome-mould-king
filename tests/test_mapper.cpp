// Host unit test for the pad -> output mapper.
#include <cmath>
#include <cstdio>

#include "../components/mould_king/mapper.h"

using namespace mkcore;

static int g_pass = 0, g_fail = 0;

#define CHECK_NEAR(what, got, want)                                               \
  do {                                                                            \
    float g_ = (got), w_ = (want);                                                \
    if (std::fabs(g_ - w_) < 1e-3f) {                                             \
      g_pass++;                                                                   \
    } else {                                                                      \
      g_fail++;                                                                   \
      printf("FAIL %s:%d %s: got %.4f want %.4f\n", __FILE__, __LINE__, what, g_, w_); \
    }                                                                             \
  } while (0)

#define CHECK(what, cond)                                    \
  do {                                                       \
    if (cond) {                                              \
      g_pass++;                                              \
    } else {                                                 \
      g_fail++;                                              \
      printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what);   \
    }                                                        \
  } while (0)

static void press(PadState &p, PadButton b, bool on) {
  const uint32_t bit = 1u << static_cast<uint8_t>(b);
  p.buttons = on ? (p.buttons | bit) : (p.buttons & ~bit);
}

static Rule axis_rule(uint8_t pad, uint16_t target, PadInput in, float dz = 0.0f) {
  Rule r;
  r.pad = pad;
  r.target = target;
  r.is_axis = true;
  r.input = in;
  r.deadzone = dz;
  return r;
}

static Rule button_rule(uint8_t pad, uint16_t target, PadButton fwd, PadButton rev, ButtonMode mode,
                        float speed = 1.0f, float step = 0.25f) {
  Rule r;
  r.pad = pad;
  r.target = target;
  r.is_axis = false;
  r.forward = fwd;
  r.reverse = rev;
  r.mode = mode;
  r.speed = speed;
  r.step = step;
  return r;
}

int main() {
  PadState pads[MAX_PADS];
  bool alive[MAX_PADS] = {true, true, false, false};
  float out[12];
  bool active[12];

  // --- axis reading & shaping ---
  pads[0].axis_y = -512;  // stick fully up
  CHECK_NEAR("left_y up = +1", read_axis(pads[0], PadInput::LEFT_Y), 1.0f);
  pads[0].axis_y = 256;
  CHECK_NEAR("left_y half down", read_axis(pads[0], PadInput::LEFT_Y), -0.5f);
  pads[0].throttle = 1023;
  pads[0].brake = 0;
  CHECK_NEAR("r2_l2 full R2", read_axis(pads[0], PadInput::R2_L2), 1.0f);
  pads[0].brake = 1023;
  CHECK_NEAR("r2_l2 both", read_axis(pads[0], PadInput::R2_L2), 0.0f);
  press(pads[0], PadButton::DPAD_LEFT, true);
  CHECK_NEAR("dpad_x left", read_axis(pads[0], PadInput::DPAD_X), -1.0f);
  pads[0] = PadState{};

  CHECK_NEAR("deadzone inside", shape_axis(0.05f, 0.08f, 1.0f, 0.0f), 0.0f);
  CHECK_NEAR("deadzone rescale", shape_axis(0.54f, 0.08f, 1.0f, 0.0f), 0.5f);
  CHECK_NEAR("deadzone full", shape_axis(-1.0f, 0.08f, 1.0f, 0.0f), -1.0f);
  CHECK_NEAR("scale", shape_axis(1.0f, 0.0f, 0.6f, 0.0f), 0.6f);
  CHECK_NEAR("expo 100%", shape_axis(0.5f, 0.0f, 1.0f, 1.0f), 0.125f);
  CHECK_NEAR("expo keeps max", shape_axis(1.0f, 0.0f, 1.0f, 0.3f), 1.0f);

  // --- evaluate: axis + invert + max-magnitude combine + dead pad ---
  {
    Mapper m;
    m.add_rule(axis_rule(0, 0, PadInput::LEFT_Y));
    Rule inv = axis_rule(1, 0, PadInput::LEFT_Y);
    inv.invert = true;
    m.add_rule(inv);
    m.add_rule(axis_rule(2, 1, PadInput::LEFT_Y));  // pad 3 is dead

    pads[0].axis_y = -256;  // +0.5
    pads[1].axis_y = -512;  // +1.0, inverted -> -1.0
    pads[2].axis_y = -512;
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("largest magnitude wins", out[0], -1.0f);
    CHECK("target 0 active", active[0]);
    CHECK_NEAR("dead pad ignored", out[1], 0.0f);
    CHECK("dead pad not active", !active[1]);
    pads[0] = pads[1] = pads[2] = PadState{};
    m.evaluate(pads, alive, out, active, 12);
    CHECK("centered stick inactive", !active[0]);
  }

  // --- momentary ---
  {
    Mapper m;
    m.add_rule(button_rule(0, 2, PadButton::TRIANGLE, PadButton::CROSS, ButtonMode::MOMENTARY, 0.7f));
    press(pads[0], PadButton::TRIANGLE, true);
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("momentary fwd", out[2], 0.7f);
    press(pads[0], PadButton::CROSS, true);
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("momentary both = stop", out[2], 0.0f);
    press(pads[0], PadButton::TRIANGLE, false);
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("momentary rev", out[2], -0.7f);
    pads[0] = PadState{};
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("momentary release", out[2], 0.0f);
  }

  // --- latch ---
  {
    Mapper m;
    m.add_rule(button_rule(0, 3, PadButton::DPAD_RIGHT, PadButton::DPAD_LEFT, ButtonMode::LATCH));
    auto tap = [&](PadButton b) {
      press(pads[0], b, true);
      m.evaluate(pads, alive, out, active, 12);
      press(pads[0], b, false);
      m.evaluate(pads, alive, out, active, 12);
    };
    tap(PadButton::DPAD_RIGHT);
    CHECK_NEAR("latch on fwd (held after release)", out[3], 1.0f);
    tap(PadButton::DPAD_LEFT);
    CHECK_NEAR("latch switch to rev", out[3], -1.0f);
    tap(PadButton::DPAD_LEFT);
    CHECK_NEAR("latch rev again = off", out[3], 0.0f);
    tap(PadButton::DPAD_RIGHT);
    m.reset();
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("reset clears latch", out[3], 0.0f);

    tap(PadButton::DPAD_RIGHT);
    bool dead[MAX_PADS] = {false, true, false, false};
    m.evaluate(pads, dead, out, active, 12);
    CHECK_NEAR("pad lost -> 0", out[3], 0.0f);
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("pad back -> still 0 (latch cleared)", out[3], 0.0f);
  }

  // --- step ---
  {
    Mapper m;
    m.add_rule(button_rule(0, 4, PadButton::R1, PadButton::L1, ButtonMode::STEP, 1.0f, 0.25f));
    auto tap = [&](PadButton b) {
      press(pads[0], b, true);
      m.evaluate(pads, alive, out, active, 12);
      press(pads[0], b, false);
      m.evaluate(pads, alive, out, active, 12);
    };
    tap(PadButton::R1);
    tap(PadButton::R1);
    CHECK_NEAR("step +2", out[4], 0.5f);
    for (int i = 0; i < 5; i++)
      tap(PadButton::R1);
    CHECK_NEAR("step clamps", out[4], 1.0f);
    for (int i = 0; i < 4; i++)
      tap(PadButton::L1);
    CHECK_NEAR("step back to 0", out[4], 0.0f);
    CHECK("step at 0 inactive", !active[4]);
    tap(PadButton::L1);
    CHECK_NEAR("step negative", out[4], -0.25f);
    press(pads[0], PadButton::L1, true);
    m.evaluate(pads, alive, out, active, 12);
    press(pads[0], PadButton::R1, true);
    m.evaluate(pads, alive, out, active, 12);
    CHECK_NEAR("step both = stop", out[4], 0.0f);
    pads[0] = PadState{};
  }

  printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
