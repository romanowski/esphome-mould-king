import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_BATTERY, STATE_CLASS_MEASUREMENT, UNIT_PERCENT

from . import CONF_MOULD_KING_ID, CONF_PAD, MOULD_KING_CHILD_SCHEMA, PAD_NUMBER

DEPENDENCIES = ["mould_king"]

# Pad battery level.
CONFIG_SCHEMA = (
    sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_BATTERY,
        state_class=STATE_CLASS_MEASUREMENT,
    )
    .extend(MOULD_KING_CHILD_SCHEMA)
    .extend({cv.Required(CONF_PAD): PAD_NUMBER})
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    var = await sensor.new_sensor(config)
    cg.add(parent.set_pad_battery_sensor(config[CONF_PAD] - 1, var))
