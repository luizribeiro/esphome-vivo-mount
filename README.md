# ESPHome for VIVO TV mounts

Move a VIVO MOUNT-E-MM070, retract it, or recall either saved position from Home Assistant. The board learns your handheld remote’s ID over the air and remembers it across reboots. No remote ID goes in YAML.

**Hardware** · [LILYGO T3-S3](https://wiki.lilygo.cc/products/t3-series/t3-s3/) with the SX1280 radio **without PA**, USB-C power, and a compatible remote with a SET button.

> [!IMPORTANT]
> Experimental. Learning and power-cycle persistence have been tested on a T3-S3. The two presets worked with the standalone prototype. ESPHome movement controls still need hardware testing. The transmit profile overlaps a [US restricted band](https://www.law.cornell.edu/cfr/text/47/15.205). Keep transmission tests in an authorized, shielded setup. For receive-only testing over USB, use [learn.yaml](learn.yaml) and tap BOOT after startup to start listening.

## Installation

Add this to your ESPHome device YAML alongside your Wi-Fi and native API settings. If you already have an `esp32` section, update it in place.

```yaml
esp32:
  board: lilygo-t3-s3
  framework:
    type: esp-idf

external_components:
  - source: github://luizribeiro/esphome-vivo-mount@main
    components: [vivo_mount]

vivo_mount:
  learn_remote:
    name: Learn remote
  status:
    name: Mount status
  position_1:
    name: Position 1
  position_2:
    name: Position 2
```

For a local checkout, [example.yaml](example.yaml) loads the component from disk.

## Learn a remote

1. Press **Learn remote** in Home Assistant. Wait for **Listening**.
2. Within 20 seconds, tap **SET** on the handheld that already operates your mount. Leave the mount’s pairing button alone.
3. Look for **Remote learned**. After a reboot, **Ready** means the saved ID loaded successfully.

Repeat to replace the saved remote. A timeout keeps the previous ID. Learning changes only the ESP32’s local settings.

## Controls

Only `learn_remote` is required. Give a button an `id` to use it with ESPHome’s `button.press` action. See [the MM070 instructions](https://m.media-amazon.com/images/I/818n%2BaAj2yL.pdf#page=3) for the mount’s behavior.

| YAML key | Action |
| --- | --- |
| `position_1`, `position_2` | Recall a saved position. |
| `up`, `down` | Send a single directional press of about 240 ms. |
| `left`, `right` | Send a lateral nudge. The MM070 manual only lists vertical movement. |
| `ok` | Tap OK to retract. Long-press reset is excluded. |
| `set` | Transmit the handheld’s SET command. Omit unless deliberately pairing a receiver. |
| `learn_remote` | Listen for SET from the handheld and save its ID locally. |
| `status` | Report learning, radio errors and transmission status as a text sensor. |

Keep the travel path clear. **Sent** confirms radio transmission. The mount provides no position feedback. Button presses are ignored while the radio is busy.

[MIT license](LICENSE)
