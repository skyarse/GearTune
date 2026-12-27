# GearTune

Native Linux configurator for wireless gaming mice and peripherals built with C++20 and Qt 6 / Kirigami for KDE Plasma (Wayland) and Flatpak.

## Current Status (Stage 1 — Read-Only Hardware Verification)

- **Supported first target:** ZAOPIN Z2 Max (CompX / Nordic nRF52840 / PixArt PAW3950, over 2.4 GHz receiver `3554:f517` or USB-C cable).
- **Safe read-only readout:** identifies the mouse (`CID`/`MID`), connection mode, battery level, voltage, firmware versions, polling rate, DPI stages and colors, LOD, debounce time, Motion Sync, Ripple Control, Angle Snapping, sensor mode, sleep timer, peak performance timeout, LED settings, and button assignments without writing to flash memory.
- **Diagnostic backup export:** saves a full JSON snapshot (including raw `[0x0000..0x00BF]` flash bytes and checksum results) for safe verification before Stage 2 write support is enabled.
- **Permanent radio safety guards:** firmware flashing (`0x0D`), receiver pairing (`0x05`/`0x06`), factory reset (`0x09`), USB identity changes (`0x0B`/`0x0C`), and test modes (`0x11`) are blocked at the protocol layer.
- **Extensible driver architecture:** device protocols live behind a modular `DeviceDriver` interface so additional mice and headsets can be added without rewriting the UI.

## One-Time USB Access Rule on Fedora

Install the session-scoped `uaccess` rule and replug your receiver or mouse:

```bash
sudo install -Dm644 packaging/70-geartune.rules /etc/udev/rules.d/70-geartune.rules
sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=hidraw
```

## Quick Start (Local Build & Safe Probe)

Build the Flatpak bundle (`org.kde.Platform//6.11` + `org.kde.Sdk//6.11`):

```bash
bash packaging/build-flatpak.sh
flatpak --user install -y --bundle GearTune-0.1.0-dev-x86_64.flatpak
flatpak run io.github.skyarse.GearTune
```

Or run the zero-write CLI probe directly on Fedora:

```bash
g++ -std=c++20 -O2 -Isrc \
  src/core/hid_descriptor.cpp src/core/hid_transport_linux.cpp src/core/json_export.cpp \
  src/drivers/compx/compx_protocol.cpp src/drivers/compx/compx_driver.cpp \
  src/cli/probe_main.cpp -o geartune-probe
./geartune-probe --out zaopin-z2-max-probe.json
```

## License

Licensed under `GPL-3.0-only` (see [LICENSE](LICENSE)). CompX / Zaopin protocol compatibility references community documentation from [hrtz](https://github.com/azaek/hrtz/blob/main/docs/PROTOCOL.md).
