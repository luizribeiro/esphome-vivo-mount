import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button, esp32, text_sensor
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32"]
AUTO_LOAD = ["button", "text_sensor"]
ns = cg.esphome_ns.namespace("vivo_mount")
Mount = ns.class_("Mount", cg.Component)
Control = ns.class_("Control", button.Button)
Key = ns.enum("Key", is_class=True)
BUTTONS = ("position_1", "position_2", "up", "down", "left", "right", "ok", "set")

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Mount),
            cv.Required("learn_remote"): button.button_schema(Control),
            **{cv.Optional(key): button.button_schema(Control) for key in BUTTONS},
            cv.Optional("status"): text_sensor.text_sensor_schema(),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    esp32.only_on_variant(supported=[esp32.VARIANT_ESP32S3]),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    if "status" in config:
        cg.add(
            var.set_status_sensor(await text_sensor.new_text_sensor(config["status"]))
        )
    for key in ("learn_remote", *BUTTONS):
        if key in config:
            await button.new_button(config[key], var, getattr(Key, key.upper()))
