// Bluetooth side of the bridge. Runs Bluepad32 + BTstack in a dedicated FreeRTOS
// task and exposes a small thread-safe API to the ESPHome component:
//   * gamepad snapshots (written by Bluepad32 callbacks on the BT thread)
//   * hub advertising frames (rotated by a BTstack timer on the BT thread)
//   * commands (pairing on/off, forget pads) executed on the BT thread
#pragma once

#include <cstddef>
#include <cstdint>

#include "mapper.h"
#include "mk_crypt.h"

namespace mkcore {

static constexpr size_t MAX_FRAMES = 16;

struct AdvFrame {
  uint8_t data[MK_ADV_LEN];
};

struct BtHostConfig {
  uint8_t max_pads{2};
  uint32_t rotation_interval_ms{25};
  uint32_t failsafe_timeout_ms{500};
  uint32_t adv_interval_ms{20};    // BLE advertising interval (20..10240 ms)
  uint32_t connect_quiet_ms{2000};  // pause hub advertising while a pad connects (0 = off)
  uint8_t adv_tx_power_level{7};    // esp_power_level_t for hub adverts (7 = +9 dBm, max)
  bool allow_new_pads{true};
};

// Starts the BT task. Call once from ESPHome setup().
void bt_host_start(const BtHostConfig &cfg);
bool bt_host_ready();
// Clock used for PadState::last_update_ms. Use it for staleness checks.
uint32_t bt_host_now_ms();

// Copies the current state of pad `idx` (0-based). Thread-safe.
void bt_host_get_pad(uint8_t idx, PadState &out);

// Replaces the frames that are rotated on air. `stop_frames` are aired instead
// when bt_host_set_frames() hasn't been called for failsafe_timeout_ms (e.g. the
// ESPHome loop is blocked), so hubs stop. Thread-safe.
void bt_host_set_frames(const AdvFrame *frames, size_t n);
void bt_host_set_stop_frames(const AdvFrame *frames, size_t n);

// Commands (executed asynchronously on the BT thread). Thread-safe.
void bt_host_allow_new_pads(bool allow);
void bt_host_forget_pads();
void bt_host_rumble(uint8_t pad_idx, uint16_t duration_ms);

// Diagnostics.
uint32_t bt_host_frames_aired();

}  // namespace mkcore
