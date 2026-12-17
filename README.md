# ESPHome for the VIVO MOUNT-E-MM070

Two optional Home Assistant buttons recall the mount’s saved positions. The target is a LILYGO T3-S3 with an SX1280 **without a power amplifier** and ESP-IDF. This experimental external component has no separate Home Assistant integration or Nix runtime dependency.

**Bench status.** Both presets worked on one MM070 with the standalone prototype. This ESPHome port needs on-device validation. The radio provides no position feedback. Presses during a transmission are ignored. The motor can continue moving after transmission ends. Keep the path clear and the physical power cutoff accessible.

**RF limits.** The bench profile is centered at 2499.936 MHz, inside the US [restricted band](https://www.law.cornell.edu/cfr/text/47/15.205). The [handheld filing](https://fccid.io/2AG62RMT-02) lists 2437 MHz. The discrepancy remains unresolved. Keep RF tests in an authorized, shielded setup. The example omits the ID and leaves the transmitter disabled.

## Try it locally

Copy `components/vivo_mount` into a `components` directory beside your ESPHome device YAML. Use [example.yaml](example.yaml) to compile offline, or merge its external_components and vivo_mount blocks into an existing T3-S3 configuration with Wi-Fi and the encrypted native API. The example alone has no network configuration.

## Install from Git

After publication, substitute the actual owner and a published release tag in this [external component](https://esphome.io/components/external_components/) template. Keep the rest of your device configuration local.

```yaml
external_components:
  - source: github://OWNER/esphome-vivo-mount@TAG
    components: [vivo_mount]

vivo_mount:
  # remote_id: !secret vivo_remote_id
  position_1:
    name: Position 1
  position_2:
    name: Position 2
```

At least one preset is required. With no remote_id the buttons do nothing. The component owns GPIO 5/3/6/7 for SCK/MISO/MOSI/CS and 8/9/36 for reset/DIO1/BUSY. Verify the board variant before use.

For a contained test, supply your own paired handheld’s three-byte identifier as a 24-bit integer under `vivo_remote_id` in local `secrets.yaml` and uncomment the remote_id line. Preserve the byte order of the three bytes immediately following the A5 header in a decoded frame. No automatic learning, pairing or factory ID is included. Keep local builds private. ESPHome resolves secrets during code generation, so generated C++ and binaries contain the configured ID.

## Develop

An installed ESPHome CLI works directly. For a pinned CLI, run the following from the repository root with uv and a C++17 compiler. Optionally enter `nix develop` first. ESPHome downloads its own ESP-IDF toolchain on the first compile.

```sh
c++ -std=c++17 -I. -fsyntax-only tests/protocol.cpp
uv run --with esphome==2026.12.1 esphome config example.yaml
uv run --with esphome==2026.12.1 esphome compile example.yaml
```

The test uses synthetic values and checks byte order, checksum wrapping, both presets, release and timing. None of these commands flashes a board.
