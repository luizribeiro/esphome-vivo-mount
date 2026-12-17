# ESPHome for VIVO TV mounts

Recall the two saved positions of a VIVO MOUNT-E-MM070 from Home Assistant. The board learns your handheld remote’s ID over the air and remembers it across reboots. No remote ID goes in YAML.

**Hardware** · [LILYGO T3-S3](https://wiki.lilygo.cc/products/t3-series/t3-s3/) with the SX1280 radio **without PA**, USB-C power, and a compatible remote with a SET button.

> [!IMPORTANT]
> Experimental. Remote learning is awaiting hardware verification. The transmit profile overlaps a [US restricted band](https://www.law.cornell.edu/cfr/text/47/15.205). Keep transmission tests in an authorized, shielded setup. For receive-only testing over USB, use [learn.yaml](learn.yaml) and tap BOOT after startup to start listening.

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

## Recall a position

Press **Position 1** or **Position 2** to recall a preset saved on the mount. Keep the travel path clear. **Sent** confirms radio transmission. The mount provides no position feedback.

You can omit either preset, both presets, or the status sensor. Only `learn_remote` is required.

[MIT license](LICENSE)
