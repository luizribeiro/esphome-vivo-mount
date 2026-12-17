import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation, pins
from esphome.components import button, esp32, text_sensor
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32"]
AUTO_LOAD = ["button", "text_sensor"]
ns = cg.esphome_ns.namespace("vivo_mount")
Mount = ns.class_("Mount", cg.Component)
Control = ns.class_("Control", button.Button)
Key = ns.enum("Key", is_class=True)
DIRECTIONS = ("up", "down", "left", "right")
BUTTONS = ("position_1", "position_2", "ok", "set", "mem1", "mem2")
DURATION = cv.All(
    cv.positive_time_period_milliseconds,
    cv.Range(min=cv.TimePeriod(milliseconds=100), max=cv.TimePeriod(seconds=30)),
)
DIRECTION_BUTTON = button.button_schema(Control).extend(
    {cv.Optional("duration"): DURATION}
)


# Reserve the radio's dedicated pins through ESPHome's GPIO registry.
OUTPUTS = {"sck_pin": 5, "mosi_pin": 6, "cs_pin": 7, "reset_pin": 8}
INPUTS = {"miso_pin": 3, "busy_pin": 36, "dio1_pin": 9}
RADIO_PINS = (*OUTPUTS, *INPUTS)


def validate_config(config):
    if "forget_remote" in config and "learn_remote" not in config:
        raise cv.Invalid("forget_remote requires learn_remote")
    if len({config[k] for k in RADIO_PINS}) != len(RADIO_PINS):
        raise cv.Invalid("Each SX1280 signal requires its own GPIO")
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Mount),
            **{
                cv.Optional(k, default=v): pins.internal_gpio_output_pin_number
                for k, v in OUTPUTS.items()
            },
            **{
                cv.Optional(k, default=v): pins.internal_gpio_input_pin_number
                for k, v in INPUTS.items()
            },
            cv.Optional("remote_id"): cv.hex_int_range(min=0, max=0xFFFFFF),
            cv.Optional("forget_remote"): button.button_schema(Control),
            cv.Optional("last_command"): text_sensor.text_sensor_schema(),
            cv.Optional("learn_remote"): button.button_schema(Control),
            **{cv.Optional(key): button.button_schema(Control) for key in BUTTONS},
            **{cv.Optional(key): DIRECTION_BUTTON for key in DIRECTIONS},
            cv.Optional("status"): text_sensor.text_sensor_schema(),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    validate_config,
    cv.has_exactly_one_key("learn_remote", "remote_id"),
    esp32.only_on_variant(supported=[esp32.VARIANT_ESP32S3]),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_pins(*(config[key] for key in RADIO_PINS)))
    if "remote_id" in config:
        cg.add(var.set_remote_id(config["remote_id"]))
    if "status" in config:
        cg.add(
            var.set_status_sensor(await text_sensor.new_text_sensor(config["status"]))
        )
    if "last_command" in config:
        cg.add(
            var.set_last_command(
                await text_sensor.new_text_sensor(config["last_command"])
            )
        )
    for key in ("learn_remote", "forget_remote", *BUTTONS, *DIRECTIONS):
        if key in config:
            await button.new_button(
                config[key],
                var,
                getattr(Key, key.upper()),
                config[key].get("duration", 0),
            )


automation.register_apply_action(
    "vivo_mount.hold",
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(Mount),
            cv.Required("direction"): cv.enum(
                {k: getattr(Key, k.upper()) for k in DIRECTIONS}, lower=True
            ),
            cv.Optional("duration", default="30s"): cv.templatable(DURATION),
        }
    ),
    automation.ApplyCall("hold({}, {})", (("direction", Key), ("duration", cg.uint32))),
)
automation.register_apply_action(
    "vivo_mount.release",
    cv.Schema({cv.GenerateID(): cv.use_id(Mount)}),
    automation.ApplyCall("release()"),
)
