import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_CONNECTIVITY

from . import CONF_MOULD_KING_ID, CONF_PAD, MOULD_KING_CHILD_SCHEMA, PAD_NUMBER

DEPENDENCIES = ["mould_king"]

# Pad connected (and sending fresh data).
CONFIG_SCHEMA = (
    binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_CONNECTIVITY, icon="mdi:controller")
    .extend(MOULD_KING_CHILD_SCHEMA)
    .extend({cv.Required(CONF_PAD): PAD_NUMBER})
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    var = await binary_sensor.new_binary_sensor(config)
    cg.add(parent.set_pad_connected_sensor(config[CONF_PAD] - 1, var))
