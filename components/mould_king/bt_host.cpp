#include "bt_host.h"

#include <atomic>
#include <cstring>

#include <esp_bt.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <btstack.h>
#include <btstack_port_esp32.h>
#include <btstack_run_loop.h>
#include <uni.h>

namespace mkcore {

static const char *const TAG = "mould_king.bt";

namespace {

// ---------------------------------------------------------------------------
// Shared state (BT thread <-> ESPHome thread)
// ---------------------------------------------------------------------------
portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;

BtHostConfig g_cfg;
std::atomic<bool> g_ready{false};
std::atomic<uint32_t> g_frames_aired{0};

PadState g_pads[MAX_PADS];

AdvFrame g_frames[MAX_FRAMES];
size_t g_num_frames = 0;
AdvFrame g_stop_frames[MAX_FRAMES];
size_t g_num_stop_frames = 0;
uint32_t g_frames_updated_ms = 0;

// Commands posted from ESPHome, consumed on the BT thread by the advertiser tick,
// which may call Bluepad32's *_unsafe() (BT-thread-only) functions directly.
std::atomic<int> g_cmd_allow_new{-1};  // -1 = none, 0/1 = requested state
std::atomic<bool> g_cmd_forget{false};
std::atomic<uint32_t> g_cmd_rumble{0};  // (pad+1) << 16 | duration_ms

uint32_t now_ms() { return (uint32_t) (esp_timer_get_time() / 1000); }

// Pad feedback (light bar / LEDs / rumble) is sent a moment after "ready" so it
// doesn't overlap the DS4 setup handshake (lightbar enable + calibration request).
static constexpr uint32_t READY_FEEDBACK_DELAY_MS = 500;
uint32_t g_ready_fx_at[MAX_PADS] = {};  // 0 = nothing pending (BT thread only)

// Hub advertising is paused briefly while a pad connects, freeing the shared radio
// for the Classic link setup (BT thread only).
uint32_t g_quiet_until = 0;
bool g_adv_paused = false;

// ---------------------------------------------------------------------------
// Advertiser (BT thread only)
// ---------------------------------------------------------------------------
btstack_timer_source_t g_adv_timer;
btstack_packet_callback_registration_t g_hci_cb;
// BTstack keeps a pointer to the advertising data until the HCI command went out,
// so alternate between two buffers.
uint8_t g_adv_buf[2][MK_ADV_LEN];
uint8_t g_adv_buf_idx = 0;
size_t g_rr = 0;
bool g_adv_started = false;
uint8_t g_last_aired[MK_ADV_LEN];
bool g_have_last = false;

void pad_rumble(uni_hid_device_t *d, uint8_t force, uint16_t duration_ms) {
  if (d == nullptr || d->report_parser.play_dual_rumble == nullptr)
    return;
  d->report_parser.play_dual_rumble(d, 0 /* start delay */, duration_ms, force /* weak */, force / 2 /* strong */);
}

void apply_ready_feedback(int idx) {
  uni_hid_device_t *d = uni_hid_device_get_instance_for_idx(idx);
  if (d == nullptr || uni_bt_conn_get_state(&d->conn) != UNI_BT_CONN_STATE_DEVICE_READY)
    return;
  // Light bar / player LEDs show the pad number: 1 blue, 2 red, 3 green, 4 pink.
  static const uint8_t colors[MAX_PADS][3] = {{0, 0, 255}, {255, 0, 0}, {0, 255, 0}, {255, 0, 128}};
  if (d->report_parser.set_lightbar_color != nullptr)
    d->report_parser.set_lightbar_color(d, colors[idx][0], colors[idx][1], colors[idx][2]);
  if (d->report_parser.set_player_leds != nullptr)
    d->report_parser.set_player_leds(d, (uint8_t) (1u << idx));
  pad_rumble(d, 0x80, 150);
}

void process_one_command() {
  const uint32_t now = now_ms();
  for (int i = 0; i < (int) MAX_PADS; i++) {
    if (g_ready_fx_at[i] != 0 && (int32_t) (now - g_ready_fx_at[i]) >= 0) {
      g_ready_fx_at[i] = 0;
      apply_ready_feedback(i);
      return;
    }
  }
  uint32_t rumble = g_cmd_rumble.exchange(0);
  if (rumble != 0) {
    int pad = (int) (rumble >> 16) - 1;
    uint16_t dur = rumble & 0xFFFF;
    pad_rumble(uni_hid_device_get_instance_for_idx(pad), 0xC0, dur);
    return;
  }
  if (g_cmd_forget.exchange(false)) {
    ESP_LOGW(TAG, "Forgetting all paired pads");
    uni_bt_del_keys_unsafe();
    return;
  }
  int allow = g_cmd_allow_new.exchange(-1);
  if (allow >= 0) {
    ESP_LOGI(TAG, "Scanning for new pads %s", allow ? "on" : "off");
    if (allow)
      uni_bt_start_scanning_and_autoconnect_unsafe();
    else
      uni_bt_stop_scanning_unsafe();
    return;
  }
}

void adv_tick(btstack_timer_source_t *ts) {
  process_one_command();

  AdvFrame frame;
  bool have = false;
  portENTER_CRITICAL(&g_lock);
  const bool stale = (now_ms() - g_frames_updated_ms) > g_cfg.failsafe_timeout_ms;
  const AdvFrame *src = stale ? g_stop_frames : g_frames;
  const size_t n = stale ? g_num_stop_frames : g_num_frames;
  if (n > 0) {
    g_rr = (g_rr + 1) % n;
    frame = src[g_rr];
    have = true;
  }
  portEXIT_CRITICAL(&g_lock);

  // Quiet period while a pad connects: stop advertising, resume afterwards.
  if ((int32_t) (g_quiet_until - now_ms()) > 0) {
    if (g_adv_started && !g_adv_paused) {
      gap_advertisements_enable(0);
      g_adv_paused = true;
    }
    have = false;
  } else if (g_adv_paused) {
    gap_advertisements_enable(1);
    g_adv_paused = false;
  }

  if (have && (!g_have_last || memcmp(g_last_aired, frame.data, MK_ADV_LEN) != 0)) {
    g_adv_buf_idx ^= 1;
    memcpy(g_adv_buf[g_adv_buf_idx], frame.data, MK_ADV_LEN);
    gap_advertisements_set_data(MK_ADV_LEN, g_adv_buf[g_adv_buf_idx]);
    memcpy(g_last_aired, frame.data, MK_ADV_LEN);
    g_have_last = true;
    if (!g_adv_started) {
      // ADV_IND: the ESP32 (BT 4.2) only allows 20 ms intervals for connectable
      // advertising; the official app uses ADV_IND as well. Connections are refused
      // in hci_event_handler().
      bd_addr_t null_addr = {0};
      const uint16_t itvl = (uint16_t) (g_cfg.adv_interval_ms * 8 / 5);  // units of 0.625 ms
      gap_advertisements_set_params(itvl, itvl, 0 /* ADV_IND */, 0, null_addr, 0x07, 0);
      gap_advertisements_enable(1);
      g_adv_started = true;
      ESP_LOGI(TAG, "Hub advertising started (%u ms interval, rotation %u ms)", (unsigned) g_cfg.adv_interval_ms,
               (unsigned) g_cfg.rotation_interval_ms);
    }
  }
  if (have)
    g_frames_aired.fetch_add(1, std::memory_order_relaxed);

  btstack_run_loop_set_timer(ts, g_cfg.rotation_interval_ms);
  btstack_run_loop_add_timer(ts);
}

const char *hci_reason_str(uint8_t r) {
  switch (r) {
    case 0x05:
      return "authentication failure";
    case 0x06:
      return "PIN or key missing (pad paired elsewhere? pair again with Share+PS)";
    case 0x08:
      return "connection timeout (radio link lost)";
    case 0x13:
      return "pad closed the connection";
    case 0x16:
      return "closed by the bridge (Bluepad32)";
    case 0x22:
      return "LMP response timeout";
    case 0x3B:
      return "unacceptable connection parameters";
    case 0x3D:
      return "MIC failure";
    case 0x3E:
      return "connection failed to be established";
    default:
      return "see Bluetooth spec error codes";
  }
}

void hci_event_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
  (void) channel;
  (void) size;
  if (packet_type != HCI_EVENT_PACKET)
    return;
  // Diagnostics for pad links: Bluepad32's own logs go to the serial port only.
  switch (hci_event_packet_get_type(packet)) {
    case HCI_EVENT_DISCONNECTION_COMPLETE: {
      const uint8_t reason = hci_event_disconnection_complete_get_reason(packet);
      ESP_LOGW(TAG, "BT link 0x%04x closed: reason 0x%02x (%s)",
               hci_event_disconnection_complete_get_connection_handle(packet), reason, hci_reason_str(reason));
      return;
    }
    case HCI_EVENT_CONNECTION_COMPLETE: {
      const uint8_t status = hci_event_connection_complete_get_status(packet);
      if (status != 0)
        ESP_LOGW(TAG, "BT connection failed: 0x%02x (%s)", status, hci_reason_str(status));
      return;
    }
    case HCI_EVENT_AUTHENTICATION_COMPLETE_EVENT: {
      const uint8_t status = hci_event_authentication_complete_get_status(packet);
      if (status != 0)
        ESP_LOGW(TAG, "BT authentication failed: 0x%02x (%s)", status, hci_reason_str(status));
      return;
    }
    case HCI_EVENT_ENCRYPTION_CHANGE: {
      const uint8_t status = hci_event_encryption_change_get_status(packet);
      if (status != 0)
        ESP_LOGW(TAG, "BT encryption failed: 0x%02x (%s)", status, hci_reason_str(status));
      return;
    }
    default:
      break;
  }
  if (hci_event_packet_get_type(packet) != HCI_EVENT_LE_META)
    return;
  const uint8_t sub = hci_event_le_meta_get_subevent_code(packet);
  if (sub == HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
    // role 1 = we are peripheral: somebody connected to our hub advertisements.
    if (hci_subevent_le_connection_complete_get_status(packet) == 0 &&
        hci_subevent_le_connection_complete_get_role(packet) == 1) {
      hci_con_handle_t h = hci_subevent_le_connection_complete_get_connection_handle(packet);
      ESP_LOGW(TAG, "Refusing BLE connection to hub advertiser");
      gap_disconnect(h);
    }
  }
}

void adv_start() {
  g_hci_cb.callback = &hci_event_handler;
  hci_add_event_handler(&g_hci_cb);
  btstack_run_loop_set_timer_handler(&g_adv_timer, &adv_tick);
  btstack_run_loop_set_timer(&g_adv_timer, g_cfg.rotation_interval_ms);
  btstack_run_loop_add_timer(&g_adv_timer);
}

// ---------------------------------------------------------------------------
// Bluepad32 platform (BT thread only)
// ---------------------------------------------------------------------------
uint32_t to_buttons(const uni_gamepad_t &gp) {
  uint32_t b = 0;
  auto set = [&b](bool on, PadButton pb) {
    if (on)
      b |= 1u << static_cast<uint8_t>(pb);
  };
  set(gp.buttons & BUTTON_A, PadButton::CROSS);
  set(gp.buttons & BUTTON_B, PadButton::CIRCLE);
  set(gp.buttons & BUTTON_X, PadButton::SQUARE);
  set(gp.buttons & BUTTON_Y, PadButton::TRIANGLE);
  set(gp.buttons & BUTTON_SHOULDER_L, PadButton::L1);
  set(gp.buttons & BUTTON_SHOULDER_R, PadButton::R1);
  set(gp.buttons & BUTTON_TRIGGER_L, PadButton::L2);
  set(gp.buttons & BUTTON_TRIGGER_R, PadButton::R2);
  set(gp.buttons & BUTTON_THUMB_L, PadButton::L3);
  set(gp.buttons & BUTTON_THUMB_R, PadButton::R3);
  set(gp.misc_buttons & MISC_BUTTON_SELECT, PadButton::SHARE);
  set(gp.misc_buttons & MISC_BUTTON_START, PadButton::OPTIONS);
  set(gp.misc_buttons & MISC_BUTTON_SYSTEM, PadButton::PS_HOME);
  set(gp.misc_buttons & MISC_BUTTON_CAPTURE, PadButton::TOUCHPAD);
  set(gp.dpad & DPAD_UP, PadButton::DPAD_UP);
  set(gp.dpad & DPAD_DOWN, PadButton::DPAD_DOWN);
  set(gp.dpad & DPAD_LEFT, PadButton::DPAD_LEFT);
  set(gp.dpad & DPAD_RIGHT, PadButton::DPAD_RIGHT);
  return b;
}

int pad_index(uni_hid_device_t *d) {
  int idx = uni_hid_device_get_idx_for_instance(d);
  return (idx >= 0 && idx < (int) MAX_PADS) ? idx : -1;
}

void plat_init(int argc, const char **argv) {
  (void) argc;
  (void) argv;
}

void plat_on_init_complete() {
  ESP_LOGI(TAG, "Bluepad32 ready");
  // Hub adverts at the configured TX power (ESP32 default is lower than max).
  const esp_err_t err = esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, (esp_power_level_t) g_cfg.adv_tx_power_level);
  ESP_LOGI(TAG, "Hub advert TX power level %u (%s)", g_cfg.adv_tx_power_level, err == ESP_OK ? "ok" : esp_err_to_name(err));
  // Paired pads reconnect by paging us: always accept incoming connections.
  uni_bt_allow_incoming_connections(true);
  // Scanning for new (unpaired) pads follows the pairing switch.
  g_cmd_allow_new.store(g_cfg.allow_new_pads ? 1 : 0);
  adv_start();
  g_ready.store(true);
}

uni_error_t plat_on_device_discovered(bd_addr_t addr, const char *name, uint16_t cod, uint8_t rssi) {
  (void) addr;
  (void) cod;
  (void) rssi;
  ESP_LOGI(TAG, "Discovered %s", name != nullptr && name[0] ? name : "controller");
  return UNI_ERROR_SUCCESS;  // Bluepad32 already filters by supported device class
}

void plat_on_device_connected(uni_hid_device_t *d) {
  ESP_LOGI(TAG, "Pad connected (slot %d)", pad_index(d) + 1);
  if (g_cfg.connect_quiet_ms > 0)
    g_quiet_until = now_ms() + g_cfg.connect_quiet_ms;
}

void plat_on_device_disconnected(uni_hid_device_t *d) {
  int idx = pad_index(d);
  ESP_LOGI(TAG, "Pad %d disconnected", idx + 1);
  if (idx < 0)
    return;
  portENTER_CRITICAL(&g_lock);
  g_pads[idx] = PadState{};
  portEXIT_CRITICAL(&g_lock);
}

uni_error_t plat_on_device_ready(uni_hid_device_t *d) {
  int idx = pad_index(d);
  if (idx < 0 || idx >= g_cfg.max_pads) {
    ESP_LOGW(TAG, "Rejecting pad: max_pads (%u) reached", g_cfg.max_pads);
    return UNI_ERROR_NO_SLOTS;
  }
  ESP_LOGI(TAG, "Pad %d ready", idx + 1);
  uint32_t at = now_ms() + READY_FEEDBACK_DELAY_MS;
  g_ready_fx_at[idx] = at == 0 ? 1 : at;

  portENTER_CRITICAL(&g_lock);
  g_pads[idx] = PadState{};
  g_pads[idx].connected = true;
  g_pads[idx].last_update_ms = now_ms();
  portEXIT_CRITICAL(&g_lock);
  return UNI_ERROR_SUCCESS;
}

void plat_on_controller_data(uni_hid_device_t *d, uni_controller_t *ctl) {
  if (ctl->klass != UNI_CONTROLLER_CLASS_GAMEPAD)
    return;
  int idx = pad_index(d);
  if (idx < 0 || idx >= g_cfg.max_pads)
    return;
  const uni_gamepad_t &gp = ctl->gamepad;
  PadState s;
  s.connected = true;
  s.last_update_ms = now_ms();
  s.axis_x = gp.axis_x;
  s.axis_y = gp.axis_y;
  s.axis_rx = gp.axis_rx;
  s.axis_ry = gp.axis_ry;
  s.brake = gp.brake;
  s.throttle = gp.throttle;
  s.buttons = to_buttons(gp);
  // Bluepad32 5: 0 = unknown, 1..255 = empty..full. PadState: 0..254, 255 = unknown.
  s.battery = ctl->battery == 0 ? 255 : (uint8_t) (ctl->battery - 1);
  portENTER_CRITICAL(&g_lock);
  g_pads[idx] = s;
  portEXIT_CRITICAL(&g_lock);
}

const uni_property_t *plat_get_property(uni_property_idx_t idx) {
  (void) idx;
  return nullptr;
}

void plat_on_oob_event(uni_platform_oob_event_t event, void *data) {
  (void) event;
  (void) data;
}

struct uni_platform *platform() {
  static struct uni_platform plat = {};
  plat.name = "esphome_mould_king";
  plat.init = plat_init;
  plat.on_init_complete = plat_on_init_complete;
  plat.on_device_discovered = plat_on_device_discovered;
  plat.on_device_connected = plat_on_device_connected;
  plat.on_device_disconnected = plat_on_device_disconnected;
  plat.on_device_ready = plat_on_device_ready;
  plat.on_controller_data = plat_on_controller_data;
  plat.get_property = plat_get_property;
  plat.on_oob_event = plat_on_oob_event;
  return &plat;
}

void bt_task(void *arg) {
  (void) arg;
  // Configure BTstack for the ESP32 VHCI controller, then run Bluepad32.
  btstack_init();
  uni_platform_set_custom(platform());
  uni_init(0, nullptr);
  btstack_run_loop_execute();  // does not return
  vTaskDelete(nullptr);
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void bt_host_start(const BtHostConfig &cfg) {
  g_cfg = cfg;
  g_frames_updated_ms = now_ms();
  xTaskCreatePinnedToCore(bt_task, "mk_bt", 8192, nullptr, 5, nullptr, 0);
}

bool bt_host_ready() { return g_ready.load(); }
uint32_t bt_host_now_ms() { return now_ms(); }

void bt_host_get_pad(uint8_t idx, PadState &out) {
  if (idx >= MAX_PADS) {
    out = PadState{};
    return;
  }
  portENTER_CRITICAL(&g_lock);
  out = g_pads[idx];
  portEXIT_CRITICAL(&g_lock);
}

void bt_host_set_frames(const AdvFrame *frames, size_t n) {
  if (n > MAX_FRAMES)
    n = MAX_FRAMES;
  portENTER_CRITICAL(&g_lock);
  memcpy(g_frames, frames, n * sizeof(AdvFrame));
  g_num_frames = n;
  g_frames_updated_ms = now_ms();
  portEXIT_CRITICAL(&g_lock);
}

void bt_host_set_stop_frames(const AdvFrame *frames, size_t n) {
  if (n > MAX_FRAMES)
    n = MAX_FRAMES;
  portENTER_CRITICAL(&g_lock);
  memcpy(g_stop_frames, frames, n * sizeof(AdvFrame));
  g_num_stop_frames = n;
  portEXIT_CRITICAL(&g_lock);
}

void bt_host_allow_new_pads(bool allow) { g_cmd_allow_new.store(allow ? 1 : 0); }
void bt_host_forget_pads() { g_cmd_forget.store(true); }
void bt_host_rumble(uint8_t pad_idx, uint16_t duration_ms) {
  g_cmd_rumble.store(((uint32_t) (pad_idx + 1) << 16) | duration_ms);
}
uint32_t bt_host_frames_aired() { return g_frames_aired.load(std::memory_order_relaxed); }

}  // namespace mkcore

// Bluepad32 log lines (see the uni_log_esp32.c replacement generated in __init__.py).
extern "C" void mk_bluepad32_log_line(const char *line) { ESP_LOGI("bluepad32", "%s", line); }
