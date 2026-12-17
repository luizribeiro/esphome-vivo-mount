import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button, esp32
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32"]
AUTO_LOAD = ["button"]
ns = cg.esphome_ns.namespace("vivo_mount")
Mount = ns.class_("Mount", cg.Component)
Preset = ns.class_("Preset", button.Button)
PRESETS = ("position_1", "position_2")

CONFIG_SCHEMA = cv.All(
    cv.Schema({
        cv.GenerateID(): cv.declare_id(Mount),
        cv.Optional("remote_id"): cv.hex_int_range(min=0, max=0xFFFFFF),
        **{cv.Optional(k): button.button_schema(Preset) for k in PRESETS},
    }).extend(cv.COMPONENT_SCHEMA),
    cv.has_at_least_one_key(*PRESETS),
    esp32.only_on_variant(supported=[esp32.VARIANT_ESP32S3]),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    if "remote_id" in config:
        cg.add(var.set_remote_id(config["remote_id"]))
    for index, key in enumerate(PRESETS):
        if key in config:
            await button.new_button(config[key], var, index)
