"""Mould King bridge: PS4 (DualShock 4) pads -> Mould King 4.0 / 6.0 hubs.

Gamepads are hosted with Bluepad32 (BTstack); hub telegrams are broadcast as
BLE advertisements through the same BTstack instance. ESPHome's own BLE
components (Bluedroid/NimBLE) cannot run at the same time.
"""

import os
from pathlib import Path
import shutil

from esphome import git
import esphome.codegen as cg
from esphome.components import esp32
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MODE, CONF_SPEED
from esphome.core import CORE, TimePeriod

CODEOWNERS = []
DEPENDENCIES = ["esp32", "wifi"]
CONFLICTS_WITH = [
    "esp32_ble",
    "esp32_ble_tracker",
    "esp32_ble_server",
    "esp32_ble_beacon",
    "bluetooth_proxy",
    "esp32_improv",
]
MULTI_CONF = False

DOMAIN = "mould_king"

BLUEPAD32_URL = "https://github.com/ricardoquesada/bluepad32.git"
# 5.0 is the first Bluepad32 line supporting ESP-IDF 5.5 (forced by ESPHome 2026.11).
BLUEPAD32_REF = "5.0.0-beta1"
# The btstack submodule commit pinned by bluepad32 5.0.0-beta1.
BTSTACK_URL = "https://github.com/bluekitchen/btstack.git"
BTSTACK_REF = "9edb5d82ea6ec4466a393415d65030929330acdf"

CONF_MOULD_KING_ID = "mould_king_id"
CONF_HUBS = "hubs"
CONF_HUB = "hub"
CONF_TYPE = "type"
CONF_INDEX = "index"
CONF_ADDRESS = "address"
CONF_MAPPINGS = "mappings"
CONF_PAD = "pad"
CONF_INPUT = "input"
CONF_BUTTONS = "buttons"
CONF_FORWARD = "forward"
CONF_REVERSE = "reverse"
CONF_OUTPUT = "output"
CONF_INVERT = "invert"
CONF_DEADZONE = "deadzone"
CONF_SCALE = "scale"
CONF_EXPO = "expo"
CONF_STEP = "step"
CONF_MAX_PADS = "max_pads"
CONF_ROTATION_INTERVAL = "rotation_interval"
CONF_FAILSAFE_TIMEOUT = "failsafe_timeout"
CONF_ADVERTISING_INTERVAL = "advertising_interval"
CONF_CONNECT_QUIET_TIME = "connect_quiet_time"
CONF_DEBUG_INPUTS = "debug_inputs"
CONF_TX_POWER = "tx_power"
CONF_CONNECT_STYLE = "connect_style"
# esp_power_level_t (ESP32): N12=0 ... P9=7
TX_POWER_LEVELS = {"-12dBm": 0, "-9dBm": 1, "-6dBm": 2, "-3dBm": 3, "0dBm": 4, "3dBm": 5, "6dBm": 6, "9dBm": 7}
CONF_CONNECT_DURATION = "connect_duration"
CONF_ALLOW_NEW_PADS = "allow_new_pads"
CONF_EMERGENCY_STOP_BUTTON = "emergency_stop_button"
CONF_CONNECT_COMBO = "connect_combo"
CONF_BLUEPAD32_REF = "bluepad32_ref"
CONF_BTSTACK_REF = "btstack_ref"

mould_king_ns = cg.esphome_ns.namespace("mould_king")
MouldKingComponent = mould_king_ns.class_("MouldKingComponent", cg.Component)
MkHub = mould_king_ns.class_("MkHub")

HubType = mould_king_ns.enum("HubType", is_class=True)
HUB_TYPES = {"mk4": HubType.MK4, "mk6": HubType.MK6}
HUB_OUTPUTS = {"mk4": 4, "mk6": 6}

HubAddress = mould_king_ns.enum("HubAddress", is_class=True)
HUB_ADDRESSES = {"7ba7": HubAddress.A7BA7, "ae18": HubAddress.AE18}

PadInput = mould_king_ns.enum("PadInput", is_class=True)
AXIS_INPUTS = {
    "left_x": PadInput.LEFT_X,
    "left_y": PadInput.LEFT_Y,
    "right_x": PadInput.RIGHT_X,
    "right_y": PadInput.RIGHT_Y,
    "l2": PadInput.L2,
    "r2": PadInput.R2,
    "r2_l2": PadInput.R2_L2,
    "dpad_x": PadInput.DPAD_X,
    "dpad_y": PadInput.DPAD_Y,
}

PadButton = mould_king_ns.enum("PadButton", is_class=True)
BUTTONS = {
    "cross": PadButton.CROSS,
    "circle": PadButton.CIRCLE,
    "square": PadButton.SQUARE,
    "triangle": PadButton.TRIANGLE,
    "l1": PadButton.L1,
    "r1": PadButton.R1,
    "l2": PadButton.L2,
    "r2": PadButton.R2,
    "l3": PadButton.L3,
    "r3": PadButton.R3,
    "share": PadButton.SHARE,
    "options": PadButton.OPTIONS,
    "ps": PadButton.PS_HOME,
    "touchpad": PadButton.TOUCHPAD,
    "dpad_up": PadButton.DPAD_UP,
    "dpad_down": PadButton.DPAD_DOWN,
    "dpad_left": PadButton.DPAD_LEFT,
    "dpad_right": PadButton.DPAD_RIGHT,
}

ButtonMode = mould_king_ns.enum("ButtonMode", is_class=True)
BUTTON_MODES = {
    "momentary": ButtonMode.MOMENTARY,
    "latch": ButtonMode.LATCH,
    "step": ButtonMode.STEP,
}

OUTPUT_LETTERS = "ABCDEF"


def output_letter(value):
    value = cv.string_strict(value).strip().upper()
    if len(value) != 1 or value not in OUTPUT_LETTERS:
        raise cv.Invalid("output must be one of A, B, C, D, E, F")
    return value


def output_index(letter: str) -> int:
    return OUTPUT_LETTERS.index(letter)


HUB_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_ID): cv.declare_id(MkHub),
        cv.Required(CONF_TYPE): cv.one_of(*HUB_TYPES, lower=True),
        cv.Optional(CONF_INDEX, default=0): cv.int_range(min=0, max=2),
        cv.Optional(CONF_ADDRESS, default="7ba7"): cv.one_of(*HUB_ADDRESSES, lower=True),
    }
)

PAD_NUMBER = cv.int_range(min=1, max=4)

_MAPPING_BASE = {
    cv.Required(CONF_PAD): PAD_NUMBER,
    cv.Required(CONF_HUB): cv.use_id(MkHub),
    cv.Required(CONF_OUTPUT): output_letter,
    cv.Optional(CONF_INVERT, default=False): cv.boolean,
}

AXIS_MAPPING_SCHEMA = cv.Schema(
    {
        **_MAPPING_BASE,
        cv.Required(CONF_INPUT): cv.one_of(*AXIS_INPUTS, lower=True),
        cv.Optional(CONF_DEADZONE, default="8%"): cv.percentage,
        cv.Optional(CONF_SCALE, default="100%"): cv.percentage,
        cv.Optional(CONF_EXPO, default="0%"): cv.percentage,
    }
)

BUTTON_MAPPING_SCHEMA = cv.Schema(
    {
        **_MAPPING_BASE,
        cv.Required(CONF_BUTTONS): cv.Schema(
            {
                cv.Optional(CONF_FORWARD): cv.one_of(*BUTTONS, lower=True),
                cv.Optional(CONF_REVERSE): cv.one_of(*BUTTONS, lower=True),
            }
        ),
        cv.Optional(CONF_MODE, default="momentary"): cv.one_of(*BUTTON_MODES, lower=True),
        cv.Optional(CONF_SPEED, default="100%"): cv.percentage,
        cv.Optional(CONF_STEP, default="25%"): cv.percentage,
    }
)


def mapping_schema(value):
    if not isinstance(value, dict):
        raise cv.Invalid("mapping must be a dictionary")
    if CONF_INPUT in value and CONF_BUTTONS in value:
        raise cv.Invalid("use either 'input' (axis) or 'buttons', not both")
    if CONF_BUTTONS in value:
        value = BUTTON_MAPPING_SCHEMA(value)
        if not value[CONF_BUTTONS]:
            raise cv.Invalid("'buttons' needs 'forward' and/or 'reverse'")
        return value
    if CONF_INPUT in value:
        return AXIS_MAPPING_SCHEMA(value)
    raise cv.Invalid("mapping needs 'input' (axis) or 'buttons'")


def _validate_esp32(config):
    if CORE.using_arduino:
        raise cv.Invalid(
            "mould_king requires 'esp32: framework: type: esp-idf' "
            "(Bluepad32/BTstack replace the Arduino Bluetooth stack)"
        )
    if esp32.get_esp32_variant() != esp32.const.VARIANT_ESP32:
        raise cv.Invalid(
            "mould_king needs an original ESP32 (e.g. esp32dev): PS4 pads use "
            "Bluetooth Classic, which ESP32-S2/S3/C3/C6/H2 do not support"
        )
    return config


def _validate_cross_refs(config):
    hubs = {str(h[CONF_ID]): h for h in config[CONF_HUBS]}
    seen_slots = {}
    for h in config[CONF_HUBS]:
        key = (h[CONF_TYPE], h[CONF_ADDRESS], h[CONF_INDEX])
        if key in seen_slots:
            raise cv.Invalid(
                f"hubs '{seen_slots[key]}' and '{h[CONF_ID]}' share type, address and "
                f"index {h[CONF_INDEX]}; give each hub its own index (set on the hub with its button)"
            )
        seen_slots[key] = h[CONF_ID]
    for i, m in enumerate(config[CONF_MAPPINGS]):
        hub = hubs.get(str(m[CONF_HUB]))
        if hub is None:
            continue  # use_id reports unknown ids
        if output_index(m[CONF_OUTPUT]) >= HUB_OUTPUTS[hub[CONF_TYPE]]:
            raise cv.Invalid(
                f"mappings[{i}]: hub '{hub[CONF_ID]}' is {hub[CONF_TYPE]} and has outputs "
                f"A-{OUTPUT_LETTERS[HUB_OUTPUTS[hub[CONF_TYPE]] - 1]}"
            )
        if m[CONF_PAD] > config[CONF_MAX_PADS]:
            raise cv.Invalid(f"mappings[{i}]: pad {m[CONF_PAD]} > max_pads ({config[CONF_MAX_PADS]})")
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(MouldKingComponent),
            cv.Optional(CONF_MAX_PADS, default=2): cv.int_range(min=1, max=4),
            cv.Optional(CONF_ROTATION_INTERVAL, default="25ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=TimePeriod(milliseconds=20), max=TimePeriod(milliseconds=200)),
            ),
            cv.Optional(CONF_FAILSAFE_TIMEOUT, default="500ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=TimePeriod(milliseconds=100), max=TimePeriod(seconds=5)),
            ),
            # BLE advertising interval for hub telegrams. Keep <= rotation_interval so
            # every telegram gets aired; larger values free radio time for the pads.
            cv.Optional(CONF_ADVERTISING_INTERVAL, default="20ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=TimePeriod(milliseconds=20), max=TimePeriod(milliseconds=1000)),
            ),
            # Pause hub advertising while a pad connects (0s = never pause).
            cv.Optional(CONF_CONNECT_QUIET_TIME, default="2s"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(max=TimePeriod(seconds=10)),
            ),
            cv.Optional(CONF_CONNECT_DURATION, default="10s"): cv.positive_time_period_milliseconds,
            # interleaved: bind telegrams mixed with the normal motion telegrams (hubs
            # that expect motion right after binding); exclusive: bind telegrams only.
            cv.Optional(CONF_CONNECT_STYLE, default="interleaved"): cv.one_of(
                "interleaved", "exclusive", lower=True
            ),
            cv.Optional(CONF_ALLOW_NEW_PADS, default=True): cv.boolean,
            # Log pad input changes (throttled) to help set up mappings.
            cv.Optional(CONF_DEBUG_INPUTS, default=False): cv.boolean,
            # Transmit power of the hub adverts (ESP32 max is +9 dBm).
            cv.Optional(CONF_TX_POWER, default="9dBm"): cv.one_of(*TX_POWER_LEVELS, space=""),
            cv.Optional(CONF_EMERGENCY_STOP_BUTTON, default="ps"): cv.Any(
                cv.one_of("none", lower=True), cv.one_of(*BUTTONS, lower=True)
            ),
            cv.Optional(CONF_CONNECT_COMBO, default=["share", "options"]): cv.ensure_list(
                cv.one_of(*BUTTONS, lower=True)
            ),
            cv.Required(CONF_HUBS): cv.All(cv.ensure_list(HUB_SCHEMA), cv.Length(min=1, max=9)),
            cv.Optional(CONF_MAPPINGS, default=[]): cv.ensure_list(mapping_schema),
            cv.Optional(CONF_BLUEPAD32_REF, default=BLUEPAD32_REF): cv.string_strict,
            cv.Optional(CONF_BTSTACK_REF, default=BTSTACK_REF): cv.string_strict,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    # Needs the native ESP-IDF build (cmake args / src cmake hooks); tested on 2026.11.2.
    cv.require_esphome_version(2026, 11, 0),
    _validate_esp32,
    _validate_cross_refs,
)

MOULD_KING_CHILD_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_MOULD_KING_ID): cv.use_id(MouldKingComponent)}
)


_CONSOLE_STUBS = {
    "cmd_nvs": ("void register_nvs(void) {}\n",),
    "cmd_system": (
        "void register_system(void) {}\n"
        "void register_system_common(void) {}\n"
        "void register_system_deep_sleep(void) {}\n"
        "void register_system_light_sleep(void) {}\n"
        "void cmd_system_version(void) {}\n",
    ),
}


def _console_stubs(bp32_components: Path) -> list[Path]:
    """bluepad32 unconditionally REQUIRES cmd_nvs/cmd_system (console helpers).
    The console is disabled here, so provide stub components that ship the real
    headers with empty implementations (the real ones pull in many IDF drivers)."""
    out_root = bp32_components.parent.parent.parent / f"{bp32_components.parent.parent.name}-stubs"
    dirs = []
    for name, (body,) in _CONSOLE_STUBS.items():
        d = out_root / name
        d.mkdir(parents=True, exist_ok=True)
        shutil.copy(bp32_components / name / f"{name}.h", d / f"{name}.h")
        (d / f"{name}_stub.c").write_text(f'#include "{name}.h"\n{body}')
        (d / "CMakeLists.txt").write_text(
            f'idf_component_register(SRCS "{name}_stub.c" INCLUDE_DIRS . REQUIRES console)\n'
        )
        dirs.append(d)
    return dirs


# Replaces bluepad32's arch/uni_log_esp32.c: route its messages (often printed in
# fragments) line by line into the ESPHome logger (tag "bluepad32"); the original
# writes to the UART only.
_UNI_LOG_REPLACEMENT = """\
// Replaced by the ESPHome mould_king component (see components/mould_king/__init__.py).
#include "uni_log.h"

#include <stdarg.h>
#include <stdio.h>

// Implemented in components/mould_king/bt_host.cpp.
void mk_bluepad32_log_line(const char* line);

static char s_line[256];
static size_t s_len;

void uni_logv(const char* format, va_list args) {
    char buf[256];
    int n = vsnprintf(buf, sizeof(buf), format, args);
    if (n <= 0)
        return;
    if (n >= (int)sizeof(buf))
        n = sizeof(buf) - 1;
    for (int i = 0; i < n; i++) {
        char c = buf[i];
        if (c == '\\n' || s_len >= sizeof(s_line) - 1) {
            s_line[s_len] = 0;
            if (s_len > 0)
                mk_bluepad32_log_line(s_line);
            s_len = 0;
            if (c == '\\n')
                continue;
        }
        if (c != '\\r')
            s_line[s_len++] = c;
    }
}
"""


def _patched_bluepad32(bp32_components: Path) -> Path:
    """Return a patched copy of the 'bluepad32' IDF component."""
    src = bp32_components / "bluepad32"
    out_root = bp32_components.parent.parent.parent / f"{bp32_components.parent.parent.name}-idf"
    marker = out_root / ".patched"
    stamp = f"{src}:v3"
    if marker.is_file() and marker.read_text() == stamp:
        return out_root / "bluepad32"
    if out_root.exists():
        shutil.rmtree(out_root)
    shutil.copytree(src, out_root / "bluepad32")
    (out_root / "bluepad32" / "arch" / "uni_log_esp32.c").write_text(_UNI_LOG_REPLACEMENT)
    marker.write_text(stamp)
    return out_root / "bluepad32"


def _patched_btstack_component(btstack_dir: Path) -> list[Path]:
    """Copy of btstack's ESP32 port component without `include(BTstack_project)`.

    That project-level helper sets the BTSTACK_ROOT IDF build property, which
    fails in IDF's script-mode requirements pass when the property isn't set at
    project level (ESPHome's generated project can't). The component itself falls
    back to the BTSTACK_ROOT variable / environment variable."""
    src = btstack_dir / "port" / "esp32" / "components" / "btstack"
    out = btstack_dir.parent / f"{btstack_dir.name}-idf" / "btstack"
    cfg = out.parent / "btstack_config"  # default btstack_config.h component
    marker = out.parent / ".patched"
    stamp = f"{src}:v2"
    if marker.is_file() and marker.read_text() == stamp:
        return [out, cfg]
    if out.parent.exists():
        shutil.rmtree(out.parent)
    shutil.copytree(src, out)
    shutil.copytree(src.parent / "btstack_config", cfg)
    cml = out / "CMakeLists.txt"
    text = cml.read_text()
    if "include(BTstack_project)" not in text:
        raise cv.Invalid("unexpected btstack component layout (BTstack_project include not found)")
    cml.write_text(text.replace("include(BTstack_project)", "# include(BTstack_project)  # removed by ESPHome mould_king"))
    marker.write_text(stamp)
    return [out, cfg]


def _setup_bluetooth_stack(config):
    """Fetch Bluepad32 + BTstack and wire them into the ESP-IDF build."""
    bp32_dir, _ = git.clone_or_update(
        url=BLUEPAD32_URL, ref=config[CONF_BLUEPAD32_REF], refresh=None, domain=DOMAIN
    )
    btstack_dir, _ = git.clone_or_update(
        url=BTSTACK_URL, ref=config[CONF_BTSTACK_REF], refresh=None, domain=DOMAIN
    )
    bp32_components = Path(bp32_dir) / "src" / "components"
    if not (bp32_components / "bluepad32").is_dir():
        raise cv.Invalid(f"expected bluepad32 IDF component in {bp32_components}")
    if not (Path(btstack_dir) / "port" / "esp32" / "components" / "btstack").is_dir():
        raise cv.Invalid(f"expected btstack ESP32 port in {btstack_dir}")
    btstack_components = _patched_btstack_component(Path(btstack_dir))
    # The btstack component locates its sources via BTSTACK_ROOT (CMake variable,
    # falling back to the environment; cmake runs as a child of this process).
    os.environ["BTSTACK_ROOT"] = str(btstack_dir)
    cg.add_cmake_arg("BTSTACK_ROOT", str(btstack_dir))

    # Re-declare EXTRA_COMPONENT_DIRS (ESPHome sets it to <build>/src just before
    # the cmake args) so IDF discovers the bluepad32 and btstack components. The
    # component directories are listed directly so bluepad32's sibling console
    # helpers (cmd_nvs, cmd_system) are not built.
    src_dir = CORE.relative_build_path("src")
    cg.add_cmake_arg(
        "EXTRA_COMPONENT_DIRS",
        ";".join(
            str(p)
            for p in (
                src_dir,
                _patched_bluepad32(bp32_components),
                *btstack_components,
                *_console_stubs(bp32_components),
            )
        ),
    )

    for comp in (
        "bt",
        "nvs_flash",
        "app_update",
        "esp_timer",
        "esp_coex",
        "lwip",
        "console",
        "driver",
        "spi_flash",
        # REQUIRES of bluepad32 5.0
        "esp_driver_gpio",
        "esp_driver_ledc",
        "esp_driver_spi",
        "esp_driver_gptimer",
        "esp_driver_uart",
    ):
        esp32.include_builtin_idf_component(comp)
    esp32.request_bluetooth()
    esp32.request_software_coexistence()

    # Link the generated ESPHome 'src' component against bluepad32 + btstack so their
    # public include dirs propagate to our sources.
    esp32.add_src_cmake(
        "idf_component_get_property(_mk_bp32_lib bluepad32 COMPONENT_LIB)\n"
        "idf_component_get_property(_mk_btstack_lib btstack COMPONENT_LIB)\n"
        "idf_component_get_property(_mk_btstack_cfg_lib btstack_config COMPONENT_LIB)\n"
        "target_link_libraries(${COMPONENT_LIB} PUBLIC ${_mk_bp32_lib} ${_mk_btstack_lib} ${_mk_btstack_cfg_lib})"
    )

    max_pads = config[CONF_MAX_PADS]
    opts = {
        # Controller in dual mode; BTstack is the host, not Bluedroid/NimBLE.
        "CONFIG_BT_ENABLED": True,
        "CONFIG_BT_CONTROLLER_ONLY": True,
        "CONFIG_BT_BLUEDROID_ENABLED": False,
        "CONFIG_BT_NIMBLE_ENABLED": False,
        "CONFIG_BTDM_CTRL_MODE_BTDM": True,
        "CONFIG_BTDM_CTRL_MODE_BLE_ONLY": False,
        "CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY": False,
        "CONFIG_BTDM_CTRL_BR_EDR_MAX_ACL_CONN": max_pads + 1,
        "CONFIG_BTDM_CTRL_BLE_MAX_CONN": 2,
        "CONFIG_BTDM_CTRL_BR_EDR_MAX_SYNC_CONN": 0,
        "CONFIG_BTDM_CTRL_AUTO_LATENCY": True,
        "CONFIG_BTDM_CTRL_MODEM_SLEEP": False,
        # Bluepad32
        "CONFIG_BLUEPAD32_PLATFORM_CUSTOM": True,
        "CONFIG_BLUEPAD32_PLATFORM_UNIJOYSTICLE": False,
        "CONFIG_BLUEPAD32_MAX_DEVICES": max_pads,
        "CONFIG_BLUEPAD32_USB_CONSOLE_ENABLE": False,
        "CONFIG_BLUEPAD32_CONSOLE_NVS_COMMAND_ENABLE": False,
        "CONFIG_BLUEPAD32_ENABLE_BLE_BY_DEFAULT": False,
        "CONFIG_BLUEPAD32_ENABLE_VIRTUAL_DEVICE_BY_DEFAULT": False,
        # Bluepad32's BLE GATT config service would advertise and fight the hub adverts.
        "CONFIG_BLUEPAD32_BLE_SERVICE_ENABLED": False,
        # BTstack
        "CONFIG_BTSTACK_AUDIO": False,
    }
    for k, v in opts.items():
        esp32.add_idf_sdkconfig_option(k, v)


async def to_code(config):
    _setup_bluetooth_stack(config)

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_max_pads(config[CONF_MAX_PADS]))
    cg.add(var.set_rotation_interval(config[CONF_ROTATION_INTERVAL].total_milliseconds))
    cg.add(var.set_failsafe_timeout(config[CONF_FAILSAFE_TIMEOUT].total_milliseconds))
    cg.add(var.set_advertising_interval(config[CONF_ADVERTISING_INTERVAL].total_milliseconds))
    cg.add(var.set_connect_quiet_time(config[CONF_CONNECT_QUIET_TIME].total_milliseconds))
    cg.add(var.set_connect_duration(config[CONF_CONNECT_DURATION].total_milliseconds))
    cg.add(var.set_allow_new_pads(config[CONF_ALLOW_NEW_PADS]))
    cg.add(var.set_debug_inputs(config[CONF_DEBUG_INPUTS]))
    cg.add(var.set_tx_power_level(TX_POWER_LEVELS[config[CONF_TX_POWER]]))
    cg.add(var.set_connect_exclusive(config[CONF_CONNECT_STYLE] == "exclusive"))
    estop = config[CONF_EMERGENCY_STOP_BUTTON]
    if estop != "none":
        cg.add(var.set_emergency_stop_button(BUTTONS[estop]))
    for b in config[CONF_CONNECT_COMBO]:
        cg.add(var.add_connect_combo_button(BUTTONS[b]))

    for h in config[CONF_HUBS]:
        hub = cg.new_Pvariable(
            h[CONF_ID],
            HUB_TYPES[h[CONF_TYPE]],
            h[CONF_INDEX],
            HUB_ADDRESSES[h[CONF_ADDRESS]],
            str(h[CONF_ID]),
        )
        cg.add(var.add_hub(hub))

    for m in config[CONF_MAPPINGS]:
        hub = await cg.get_variable(m[CONF_HUB])
        pad = m[CONF_PAD] - 1
        out = output_index(m[CONF_OUTPUT])
        if CONF_INPUT in m:
            cg.add(
                var.add_axis_rule(
                    pad,
                    hub,
                    out,
                    AXIS_INPUTS[m[CONF_INPUT]],
                    m[CONF_INVERT],
                    m[CONF_DEADZONE],
                    m[CONF_SCALE],
                    m[CONF_EXPO],
                )
            )
        else:
            btns = m[CONF_BUTTONS]
            fwd = BUTTONS[btns[CONF_FORWARD]] if CONF_FORWARD in btns else PadButton.NONE
            rev = BUTTONS[btns[CONF_REVERSE]] if CONF_REVERSE in btns else PadButton.NONE
            cg.add(
                var.add_button_rule(
                    pad,
                    hub,
                    out,
                    fwd,
                    rev,
                    BUTTON_MODES[m[CONF_MODE]],
                    m[CONF_INVERT],
                    m[CONF_SPEED],
                    m[CONF_STEP],
                )
            )
