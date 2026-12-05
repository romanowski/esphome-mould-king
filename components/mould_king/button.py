import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import CONF_TYPE, ENTITY_CATEGORY_CONFIG

from . import CONF_MOULD_KING_ID, MOULD_KING_CHILD_SCHEMA, mould_king_ns

DEPENDENCIES = ["mould_king"]

MkConnectButton = mould_king_ns.class_("MkConnectButton", button.Button, cg.Parented.template())
MkStopButton = mould_king_ns.class_("MkStopButton", button.Button, cg.Parented.template())
MkForgetPadsButton = mould_king_ns.class_("MkForgetPadsButton", button.Button, cg.Parented.template())

CONFIG_SCHEMA = cv.typed_schema(
    {
        # Broadcast connect/bind telegrams (put the hub in pairing mode first).
        "connect": button.button_schema(MkConnectButton, icon="mdi:link-variant").extend(
            MOULD_KING_CHILD_SCHEMA
        ),
        # Emergency stop: zero all outputs, latched buttons and HA values.
        "stop": button.button_schema(MkStopButton, icon="mdi:stop-circle").extend(MOULD_KING_CHILD_SCHEMA),
        # Delete all stored pad pairings.
        "forget_pads": button.button_schema(
            MkForgetPadsButton, icon="mdi:controller-off", entity_category=ENTITY_CATEGORY_CONFIG
        ).extend(MOULD_KING_CHILD_SCHEMA),
    },
    key=CONF_TYPE,
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MOULD_KING_ID])
    var = await button.new_button(config)
    await cg.register_parented(var, parent)
