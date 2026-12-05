import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import CONF_OUTPUT, ENTITY_CATEGORY_NONE, UNIT_PERCENT

from . import (
    CONF_HUB,
    CONF_MOULD_KING_ID,
    MOULD_KING_CHILD_SCHEMA,
    MkHub,
    mould_king_ns,
    output_index,
    output_letter,
)

DEPENDENCIES = ["mould_king"]

MkOutputNumber = mould_king_ns.class_("MkOutputNumber", number.Number, cg.Parented.template())

CONFIG_SCHEMA = (
    number.number_schema(
        MkOutputNumber,
        unit_of_measurement=UNIT_PERCENT,
        icon="mdi:engine",
        entity_category=ENTITY_CATEGORY_NONE,
    )
    .extend(MOULD_KING_CHILD_SCHEMA)
    .extend(
        {
            cv.Required(CONF_HUB): cv.use_id(MkHub),
            cv.Required(CONF_OUTPUT): output_letter,
        }
    )
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    hub = await cg.get_variable(config[CONF_HUB])
    var = await number.new_number(config, min_value=-100, max_value=100, step=1)
    await cg.register_parented(var, parent)
    out = output_index(config[CONF_OUTPUT])
    cg.add(var.set_target(hub, out))
    cg.add(parent.register_output_number(hub, out, var))
    cg.add(var.publish_state(0))
