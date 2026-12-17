# ESPHome for VIVO TV mounts

Move a VIVO MOUNT-E-MM070, retract it, or recall either saved position from Home Assistant. Learn the ID from your handheld or supply a fixed ID in ESPHome.

> [!IMPORTANT]
> The transmit profile overlaps a [US restricted band](https://www.law.cornell.edu/cfr/text/47/15.205). Keep transmission tests in an authorized, shielded setup. For receive-only testing over USB, use [learn.yaml](learn.yaml) and tap BOOT after startup to start listening.

## Hardware compatibility

Tested with a **VIVO MOUNT-E-MM070** and handheld remotes bearing FCC ID [`2AG62RMT-02`](https://fccid.io/2AG62RMT-02). A handheld with a SET button is only needed for learning.

| Board or radio | Support |
| --- | --- |
| LILYGO T3-S3 V1.3 · SX1280 **without PA** | Tested with USB-C power. ESPHome learned the remote ID and retained it through a power cycle. |
| LILYGO T3-S3 · SX1280 **with PA** | Unsupported. The driver does not control the external power amplifier. |
| Other ESP32-S3 boards with an SX1280 | Untested. The driver uses the T3-S3 pin assignments. |
| SX1262, SX1276 or SX1278 | Incompatible. These are sub-GHz radios. |

**Check the radio variant before flashing.** PA stands for power amplifier. If you see `SX1280 PA` or a circled `PA`, skip this build. If the board is unmarked, confirm the non-PA variant from your order details. Compare your board with [LILYGO’s SX1280 hardware guide](https://github.com/Xinyuan-LilyGO/LilyGo-LoRa-Series/blob/master/docs/en/t3_s3_sx1280/t3_s3_sx1280_hw.md).

The standalone prototype recalled both saved positions on the MM070. ESPHome movement controls still need hardware testing.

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

## SX1280 wiring

The T3-S3 needs no pin configuration. For a separate non-PA SX1280 on an ESP32-S3, override these defaults under `vivo_mount`. Use seven distinct GPIOs dedicated to the radio. The component drives SPI directly. Other boards are untested.

| Signal | SCK | MOSI | MISO | CS | RESET | BUSY | DIO1 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Option | `sck_pin` | `mosi_pin` | `miso_pin` | `cs_pin` | `reset_pin` | `busy_pin` | `dio1_pin` |
| Default GPIO | 5 | 6 | 3 | 7 | 8 | 36 | 9 |

## Remote ID

Choose exactly one of `learn_remote` and `remote_id`.

### Learn from a handheld

1. Press **Learn remote** in Home Assistant.
2. Within 20 seconds, tap **SET** on the handheld that already operates your mount. Leave the mount’s pairing button alone.

The optional **Mount status** sensor reports **Remote learned** on success. After a reboot, **Ready** means the board loaded the saved ID.

Repeat to replace the saved remote. A timeout keeps the previous ID. Learning changes only the ESP32’s local settings.

### Use a fixed ID

For a known 24-bit ID, replace the `vivo_mount` block above with the following and define `vivo_remote_id` in your local `secrets.yaml` as a six-digit hexadecimal integer with a `0x` prefix.

```yaml
vivo_mount:
  remote_id: !secret vivo_remote_id
  up:
    name: Raise for two seconds
    duration: 2s
  down:
    name: Lower
```

Fixed mode bypasses saved preferences and leaves any learned ID intact. The build embeds the fixed ID in generated code and firmware. Keep both private.

The mount must recognize the ID. A new ID would require pairing with the receiver. Sending `set` for a new ID is experimental and may replace an existing pairing.

## Controls

Give a button an `id` to use it with ESPHome’s `button.press` action. See [the MM070 instructions](https://m.media-amazon.com/images/I/818n%2BaAj2yL.pdf#page=3) for the mount’s behavior.

| YAML key | Action |
| --- | --- |
| `position_1`, `position_2` | Recall a saved position. |
| `mem1`, `mem2` | **Overwrite** the corresponding saved position by holding the preset for 2.15 seconds. |
| `up`, `down` | Nudge for about 240 ms by default, or configure `duration`. |
| `left`, `right` | Send a lateral nudge. The MM070 manual only lists vertical movement. |
| `ok` | Tap OK to retract. Long-press reset is excluded. |
| `set` | Transmit the handheld’s SET command. Omit unless deliberately pairing a receiver. |
| `learn_remote` | Listen for SET from the handheld and save its ID locally. |
| `forget_remote` | Clear the ID stored on this board. Only available with `learn_remote`. The mount keeps its pairing. |
| `last_command` | Show the last successfully transmitted command since boot. |
| `status` | Report learning, radio errors and transmission status as a text sensor. |

Memory writes are opt-in. Add the following under `vivo_mount` only if you want a single button press to replace an existing preset. The remote repeats the preset command for as long as you hold MEM. The [manual](https://m.media-amazon.com/images/I/71njnCnZteL.pdf#page=2) specifies two seconds to save. The component adds 150 ms of margin. Saving to the mount has not been tested.

```yaml
  mem1:
    name: Save current position to 1
  mem2:
    name: Save current position to 2
```

Keep the travel path clear. **Sent** confirms radio transmission. The mount provides no position feedback. Button presses are ignored while the radio is busy.

## Timed holds and physical buttons

Set `duration` on a directional button for a fixed press, or use `vivo_mount.hold` in an automation. Give the component `id: tv` under `vivo_mount`. A timed action starts immediately and returns while the board sends the hold.

```yaml
then:
  - vivo_mount.hold:
      id: tv
      direction: down
      duration: 3s
```

For a physical pushbutton wired to ground, use a free input GPIO and release when the switch opens. The board repeats the command locally until release or the timeout, whichever comes first.

```yaml
binary_sensor:
  - platform: gpio
    id: physical_up
    pin:
      number: GPIO4
      mode: INPUT_PULLUP
      inverted: true
    filters:
      - delayed_on_off: 20ms
    on_press:
      - vivo_mount.hold:
          id: tv
          direction: up
    on_release:
      - vivo_mount.release:
          id: tv
```

Holds accept `up`, `down`, `left` and `right`. Durations range from 100 ms to 30 s. Omitting the action duration selects the 30 s cutoff. Release ends an active directional press and sends the remote’s release sequence. It cannot cancel automatic preset travel. See [the complete test configuration](tests/hold.yaml).

## Troubleshooting

- **BUSY timeout** or **SPI mismatch** — check radio power, RESET and SPI wiring.
- **Stale IRQ** or **TX timeout** — check the DIO1 connection.
- **Timing error** — the board missed a frame deadline. Check other workloads before trying again.
- **Learning timed out** — no matching SET pair arrived within 20 seconds. The previous ID is unchanged.

[MIT license](LICENSE)
