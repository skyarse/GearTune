# GearTune

Native Linux configurator for wireless gaming mice and peripherals built with C++20 and Qt 6 / Kirigami for KDE Plasma (Wayland) and Flatpak.

## Supported devices and diagnostics

- GearTune reads the ZAOPIN Z2 Max (CompX / PixArt PAW3950) over the 2.4 GHz receiver `3554:f517` or a USB-C cable.
- The `dev` build recognizes CID 7, MID 14 as a ZAOPIN Z2 Max with the `3554:f517` 8K receiver (device type 5). Other connections for MID 14 retain read-only diagnostics until confirmed.
- **Safe read-only readout:** identifies the mouse (`CID`/`MID`), connection mode, battery level, voltage, firmware versions, polling rate, DPI stages and colors, LOD, debounce time, Motion Sync, Ripple Control, Angle Snapping, sensor mode, sleep timer, peak performance timeout, LED settings, and button assignments without writing to flash memory.
- **Diagnostic export:** JSON schema 2 includes `backup_complete`, the raw settings bytes and checksum results. A complete snapshot requires an identified, online mouse and a verified 192-byte settings block (`0x0000..0x00BF`) for every listed device. Macro and shortcut contents are outside that block. Unavailable DPI values, colors and button actions are `null`.
- **Permanent radio safety guards:** firmware flashing (`0x0D`), receiver pairing (`0x05`/`0x06`), factory reset (`0x09`), USB identity changes (`0x0B`/`0x0C`), and test modes (`0x11`) are blocked at the protocol layer.
- **Extensible driver architecture:** device protocols live behind a modular `DeviceDriver` interface so additional mice and headsets can be added without rewriting the UI.

## Profiles and DPI

DPI levels are read-only, including on the ZAOPIN Z2 Max 8K. The CompX flash write command targets whichever profile is active when the mouse receives it. A profile switch can redirect a change to the DPI value, level count or active level even after the last profile check. GearTune blocks this command.

Keep the same profile active during a scan. GearTune checks the profile between chunks and compares two reads of the settings block. If the profile cannot be verified or the reads disagree, the report has `backup_complete: false`. Select **Refresh** to retry. An incomplete report can be saved to a new file without replacing an existing backup.

Earlier development builds saved the original profile's levels under `dpi-history` in the application data directory. In Flatpak this is normally `~/.var/app/io.github.skyarse.GearTune/data/skyarse/GearTune/dpi-history/`. Check the recorded profile before using these values. They cannot restore a different profile affected by a switch.

## One-Time USB Access Rule on Fedora

The Flatpak uses `--device=all` for direct access to `/dev/hidraw*`. This exposes other devices allowed by the host. Linux still enforces the active user's permissions.

Copy the rule command from Settings and run it in a host terminal, or install the session-scoped `uaccess` rule from the repository as shown below. Replug the receiver or mouse afterwards.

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

Or run the read-only CLI probe directly on Fedora:

```bash
g++ -std=c++20 -O2 -Isrc \
  src/core/hid_descriptor.cpp src/core/hid_transport_linux.cpp src/core/json_export.cpp \
  src/drivers/compx/compx_protocol.cpp src/drivers/compx/compx_driver.cpp \
  src/cli/probe.cpp src/cli/probe_main.cpp -o geartune-probe
./geartune-probe --out zaopin-z2-max-probe.json
```

Both `geartune-probe` and `geartune --probe` accept `--json` for standard output and `--out <file>` for atomic file export. Use a new filename for incomplete reports. A successful export only confirms that the file was saved. Check `backup_complete` before relying on its settings.

## License

Licensed under `GPL-3.0-only` (see [LICENSE](LICENSE)). CompX / Zaopin protocol compatibility references community documentation from [hrtz](https://github.com/azaek/hrtz/blob/main/docs/PROTOCOL.md).
