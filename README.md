# Mould King bridge: PS4 pads → Mould King 4.0 / 6.0 hubs (ESPHome)

An ESP32 running ESPHome that pairs up to 4 PS4 (DualShock 4) pads over Bluetooth Classic
and drives Mould King 4.0 / 6.0 hubs by broadcasting their BLE telegrams. It also shows up
in Home Assistant (pad status, battery, manual motor control, kill switch).

No wiring: power the ESP32 over USB. **Board: an original ESP32** (`esp32dev`,
ESP32-WROOM-32/WROVER). ESP32-S3/C3/C6 cannot talk to PS4 pads (no Bluetooth Classic).

Bluepad32 also supports other pads (PS5, Xbox, Switch Pro, 8BitDo); button names
below use PS4 labels.

## Deploy from Home Assistant (ESPHome add-on)

Requires ESPHome **2026.11 or newer**. The component code is fetched from this repo, and
everything else is plain YAML.

1. In the ESPHome dashboard, create a new device and replace its YAML with
   [`ha/mk-bridge.yaml`](ha/mk-bridge.yaml). It uses the usual secrets: `wifi_ssid`,
   `wifi_password`, `esp_api_key` and `ota_secret`.
2. Adjust `hubs:` and `mappings:` to your machines (see [Configuration](#configuration)).
3. **Install.** The first time, plug the ESP32 into the HA host by USB, or into your
   browser via *Install → Plug into this computer*. After that, *Install → Wirelessly*.

The first build downloads ESP-IDF and compiles BTstack. Expect 15–30 minutes on a
Raspberry Pi; later builds are fast. The component is cached and refreshed daily
(`refresh: 1d`). Pin a commit with `@<sha>` instead of `@main` if you prefer.

## Local development in Docker

Nothing gets installed on the Mac. Requires Docker (Colima is fine: `colima start --cpu 4 --memory 6`).

```sh
cp secrets.yaml.example secrets.yaml   # fill in WiFi; api key: openssl rand -base64 32
make test        # cipher + mapper unit tests
make compile     # build firmware (first run downloads ESP-IDF into a Docker volume, ~10 min)
make factory     # prints the path of firmware.factory.bin
```

**First flash (USB):** Docker on macOS can't reach USB devices. Open https://web.esphome.io
in Chrome/Edge, connect the ESP32, choose *Install* and pick
`.esphome/build/mk-bridge/build/firmware.factory.bin`.

**After that, over WiFi:**

```sh
make ota  IP=192.168.1.50
make logs IP=192.168.1.50
make dashboard            # optional ESPHome dashboard on http://localhost:6052
```

Then add the device in Home Assistant (Settings → Devices → ESPHome) using the API key.

## First use

1. **Pair a pad:** make sure *Allow new pads* is on (it is at boot). Hold **Share + PS**
   on the DS4 until the light bar flashes fast. When it connects, the light bar turns
   **blue** for pad 1, **red** for pad 2, green for pad 3, pink for pad 4, and the pad rumbles.
   Paired pads reconnect later with just **PS**.
2. **Choose the hub's index** with the button on the hub (1/2/3 flashes = index 0/1/2).
   It must match `index:` in the YAML. Two hubs of the same type need different indexes.
3. **Bind the hub:** switch it on (it blinks), then do one of these:
   - reboot the bridge (it sends bind telegrams for `connect_duration` after boot),
   - press **Connect hubs** in HA,
   - hold **Share + Options** on any pad.
4. Drive.

**Safety:**
- **PS** on any pad is an emergency stop. It zeroes all outputs, latched buttons
  and HA values.
- **Outputs enabled** (HA) is a kill switch.
- If a pad drops or goes silent for `failsafe_timeout`, its outputs stop.
- If the ESPHome loop stalls (e.g. during OTA), the BT thread broadcasts stop telegrams.

## Configuration

```yaml
mould_king:
  max_pads: 2                 # 1-4
  rotation_interval: 25ms     # time each telegram stays on air before the next one
  failsafe_timeout: 500ms
  advertising_interval: 20ms  # hub telegram air rate; raise (e.g. 50ms) to free radio for pads
  connect_quiet_time: 2s      # pause hub telegrams while a pad connects (0s = off)
  connect_duration: 10s       # how long bind telegrams are sent
  connect_style: interleaved  # interleaved (bind + motion) or exclusive (bind only)
  tx_power: 9dBm              # hub advert power, -12dBm..9dBm (ESP32 max 9dBm)
  allow_new_pads: true        # initial state of the pairing switch
  debug_inputs: false         # log pad input changes (max 4/s per pad) while setting up
  emergency_stop_button: ps   # or 'none'
  connect_combo: [share, options]
  hubs:
    - id: crane
      type: mk6               # mk6 (outputs A-F) or mk4 (outputs A-D)
      index: 0                # 0-2, set on the hub
      address: 7ba7           # 7ba7 (default) or ae18, see Troubleshooting
  mappings: [...]
```

### Mappings

Every rule maps one pad input to one hub output. You can add any number of rules:
several pads can drive one hub, and one pad can drive several hubs. When more than
one rule targets the same output, the value with the largest magnitude wins.

**Axis rules:**

```yaml
- pad: 1
  hub: crane
  output: A
  input: left_y      # see input list below
  invert: false
  deadzone: 8%       # default 8%
  scale: 100%        # max speed
  expo: 0%           # 0-100 %, softer around center
```

Inputs:
- **Sticks:** `left_x`, `left_y`, `right_x`, `right_y`. Up and right are positive.
- **Triggers:** `l2` and `r2`, each 0 to 1.
- **`r2_l2`:** R2 forward, L2 reverse.
- **D-pad as axes:** `dpad_x` and `dpad_y`, each -1, 0 or 1.

**Button rules:**

```yaml
- pad: 2
  hub: truck
  output: C
  buttons: { forward: dpad_right, reverse: dpad_left }   # either may be omitted
  mode: latch        # momentary (default) | latch | step
  speed: 100%        # momentary/latch speed, step-mode limit
  step: 25%          # step mode increment
```

Modes:
- **`momentary`:** the output runs while the button is held. Holding both buttons stops it.
- **`latch`:** a tap starts the output at `speed`. Tapping the same button again stops it;
  tapping the other button reverses.
- **`step`:** each tap adds or subtracts `step`, up to ±`speed`. Pressing both buttons stops it.

Buttons: `cross circle square triangle l1 r1 l2 r2 l3 r3 share options ps touchpad
dpad_up dpad_down dpad_left dpad_right`.

### Home Assistant entities

```yaml
switch:
  - { platform: mould_king, type: enable,  name: "Outputs enabled" }
  - { platform: mould_king, type: pairing, name: "Allow new pads" }
button:
  - { platform: mould_king, type: connect,     name: "Connect hubs" }
  - { platform: mould_king, type: stop,        name: "Emergency stop" }
  - { platform: mould_king, type: forget_pads, name: "Forget pads" }
number:   # -100..100 %, used while no pad rule drives that output
  - { platform: mould_king, hub: crane, output: A, name: "Crane A" }
binary_sensor:
  - { platform: mould_king, pad: 1, name: "Pad 1 connected" }
sensor:
  - { platform: mould_king, pad: 1, name: "Pad 1 battery" }
text_sensor:
  - { platform: mould_king, type: status, name: "Bridge status" }      # "Pads 1/2 | driving crane | pairing on"
  - { platform: mould_king, type: pad, pad: 1, name: "Pad 1" }         # "connected, battery 80%"
  - { platform: mould_king, type: hub, hub: crane, name: "Crane" }     # "binding (7s left)" / "idle" / "A +45%  B -20%"
```

Hubs never answer, so a hub's status shows what the bridge is *sending* it, not a
confirmation that the hub is listening.

## How it works

```
DS4 pads ──BT Classic──► Bluepad32 (BTstack task, core 0) ──► pad snapshots ─┐
                                                                              ▼
HA entities ◄──► ESPHome loop: mapper → hub outputs → MK telegrams → MouldKingCrypt
                                                                              │
Mould King hubs ◄──BLE adverts (ADV_IND, 20 ms)── BTstack timer rotates frames ┘
```

- **MK4:** one telegram drives all three MK4 slots (4-bit speed per output, 7 steps per
  direction). A hub listens to the 4 channels of its index.
- **MK6:** one telegram per hub (8-bit speed per output).
- **Rotation:** the bridge rotates the telegrams every `rotation_interval`. Each hub needs
  about 10 telegrams per second or it stops. With the default 25 ms, up to 4 telegrams fit
  in the rotation (e.g. one MK4 group plus 3 MK6 hubs).
- **Why ESP-IDF:** ESPHome's own BLE components can't run together with Bluepad32. The
  bridge needs `framework: esp-idf` and refuses `esp32_ble*` / `bluetooth_proxy`.

## Troubleshooting

- **Hub never binds:** try `address: ae18` on that hub. The official MK+tech app uses
  `ae 18` in newer captures, while older tools use `7b a7`.
- **MK4 v2 (newer 4-port modules, e.g. from set 13112):** they use the MK6 protocol.
  Set `type: mk6` for them. If the hub reacts to binding but falls back to blinking,
  try `address: ae18`, or `connect_style: exclusive`.
- **Motors stutter with many hubs:** lower `rotation_interval` (minimum 20 ms) or use fewer
  telegrams. All MK4 hubs share one telegram, so they're free.
- **Pad connects, then drops within a second:** check the log for
  `BT link ... closed: reason 0x..`.
  - `0x08` / `0x22`: radio contention. Try `advertising_interval: 50ms` together with
    `rotation_interval: 50ms`, or a longer `connect_quiet_time`.
  - `0x13`: the pad hung up. Reset it with the pinhole button next to L2 and pair again.
  - `0x05` / `0x06`: pairing keys. Press *Forget pads*, then pair with Share + PS.
- **Pad won't pair:** turn on *Allow new pads*, or press *Forget pads* and pair again.
  On a PC or PS4 the pad may still be bonded to that console.

## Files

| Path | Purpose |
| --- | --- |
| `mk-bridge.yaml` | device config |
| `components/mould_king/` | ESPHome external component |
| `├─ __init__.py` | schema, codegen, fetches and wires Bluepad32 + BTstack into the IDF build |
| `├─ bt_host.cpp` | Bluepad32 platform + BLE advertiser (BT thread) |
| `├─ mould_king.cpp` | ESPHome component: safety, mapping, frame building |
| `├─ mapper.cpp` | pad → output rules (host-tested) |
| `├─ mk_crypt.cpp`, `mk_telegram.cpp` | Mould King cipher and telegrams (host-tested) |
| `tests/`, `tools/mk_vectors.py` | unit tests against the mkconnect-python reference |

See `THIRD-PARTY-NOTICES.md`. BTstack is free for non-commercial use only.
