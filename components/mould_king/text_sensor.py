import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_HUB, CONF_MOULD_KING_ID, CONF_PAD, MOULD_KING_CHILD_SCHEMA, PAD_NUMBER, MkHub

DEPENDENCIES = ["mould_king"]

CONFIG_SCHEMA = cv.typed_schema(
    {
        # Bridge summary, e.g. "Pads 1/2 | driving crane | pairing on".
        "status": text_sensor.text_sensor_schema(icon="mdi:information-outline").extend(
            MOULD_KING_CHILD_SCHEMA
        ),
        # "disconnected" / "connected, battery 80%".
        "pad": text_sensor.text_sensor_schema(icon="mdi:controller")
        .extend(MOULD_KING_CHILD_SCHEMA)
        .extend({cv.Required(CONF_PAD): PAD_NUMBER}),
        # What the bridge sends to the hub: "binding (7s left)" / "idle" / "A +45%  B -20%".
        # Hubs never answer, so this is not a confirmation that the hub is connected.
        "hub": text_sensor.text_sensor_schema(icon="mdi:toy-brick-outline")
        .extend(MOULD_KING_CHILD_SCHEMA)
        .extend({cv.Required(CONF_HUB): cv.use_id(MkHub)}),
    },
    key=CONF_TYPE,
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    var = await text_sensor.new_text_sensor(config)
    if config[CONF_TYPE] == "status":
        cg.add(parent.set_status_text_sensor(var))
    elif config[CONF_TYPE] == "pad":
        cg.add(parent.set_pad_text_sensor(config[CONF_PAD] - 1, var))
    else:
        hub = await cg.get_variable(config[CONF_HUB])
        cg.add(parent.set_hub_text_sensor(hub, var))
