import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import CONF_TYPE, ENTITY_CATEGORY_CONFIG

from . import CONF_MOULD_KING_ID, MOULD_KING_CHILD_SCHEMA, mould_king_ns

DEPENDENCIES = ["mould_king"]

MkEnableSwitch = mould_king_ns.class_("MkEnableSwitch", switch.Switch, cg.Parented.template())
MkPairingSwitch = mould_king_ns.class_("MkPairingSwitch", switch.Switch, cg.Parented.template())

CONFIG_SCHEMA = cv.typed_schema(
    {
        # Master switch: off = all hubs receive stop telegrams.
        "enable": switch.switch_schema(MkEnableSwitch, icon="mdi:engine-outline").extend(
            MOULD_KING_CHILD_SCHEMA
        ),
        # Allow new (unpaired) pads to pair. Paired pads can always reconnect.
        "pairing": switch.switch_schema(
            MkPairingSwitch, icon="mdi:controller", entity_category=ENTITY_CATEGORY_CONFIG
        ).extend(MOULD_KING_CHILD_SCHEMA),
    },
    key=CONF_TYPE,
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    var = await switch.new_switch(config)
    await cg.register_parented(var, parent)
    if config[CONF_TYPE] == "enable":
        cg.add(parent.set_enable_switch(var))
    else:
        cg.add(parent.set_pairing_switch(var))
