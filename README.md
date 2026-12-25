# LEOBOG Hi75C Pro over 2.4 GHz for OpenRGB (Linux)

An OpenRGB plugin that adds the LEOBOG Hi75C Pro as an 81-key RGB keyboard when it is connected through its 2.4 GHz dongle (`3554:FA09`). It has `Direct` and `Off` modes and works with SDK clients such as ambient lighting. The wired keyboard is supported by OpenRGB itself.

Tested with OpenRGB 1.1 (plugin API 5) and Qt 6.12 on CachyOS.

## Install

Needs cmake, a C++17 compiler, Qt 6, nlohmann-json and Python 3.

```sh
sudo ./scripts/install-udev.sh          # once: access to the dongle's lighting interface
systemctl --user stop openrgb           # or close OpenRGB
./scripts/install.sh                    # build, test, install, enable
systemctl --user start openrgb
```

`install.sh` changes two settings in `~/.config/OpenRGB/OpenRGB.json` and keeps a copy as `OpenRGB.json.before-hi75c`:

- **Serve All Controllers** is turned on. Without it OpenRGB hides plugin devices from SDK clients.
- The plugin is marked as enabled. OpenRGB otherwise copies that flag from the last plugin in its list.

Rebuild after an OpenRGB update that changes the plugin API, or a new major Qt version.

OpenRGB must run with its GUI (`--startminimized --server` is fine). Plugins are loaded by the GUI, not by a plain `--server`.

## Uninstall

```sh
./scripts/uninstall.sh
sudo rm /etc/udev/rules.d/61-openrgb-hi75c-pro-dongle.rules
```

## Ambient lighting

Any SDK client that mirrors the screen to a keyboard works. The LED grid follows the physical key positions, 6 rows by 16 columns. Clients should reconnect when the server announces a new device list, because the keyboard only appears once it has answered through the dongle.

## Settings

Optional, in `OpenRGB.json` while OpenRGB is closed:

```json
"Hi75CProDongle": { "idle_timeout_s": 600 }
```

| Key | Default | Meaning |
|---|---|---|
| `idle_timeout_s` | 0 (never) | Stop repeating an unchanged picture after this long. The keyboard then returns to its own effect. |
| `max_packets` | 10 | Radio packets per frame. 10 allows 14 colors at once; more may stutter. |
| `min_frame_ms` | 40 | Shortest time between frames. |
| `keepalive_ms` | 750 | How often an unchanged picture is repeated. |

## Test tool

`build/hi75cctl` talks to the dongle directly. Close OpenRGB first.

```
hi75cctl info              link and model, sends no colors
hi75cctl solid FF0000 5    all keys red for 5 seconds
hi75cctl sweep             light the 81 keys one by one
hi75cctl rainbow           animation through the same path as the plugin
```

## Safety

Writing *settings* to this keyboard family over 2.4 GHz is reported to brick it. `Transport::Send()` is the only way to the hardware. It refuses everything except live colors (`0x88`) and empty model and link queries (`0x05`, `0x07`), and refuses colors until the keyboard has answered with model `0xA3`. Nothing is saved to the keyboard. `tests/tests.cpp` checks all 256 command IDs.

## How the link behaves

Measured on a Hi75C Pro:

- Every message replaces the whole picture. Keys that are not listed go dark, so full frames are always sent.
- Colors are not acknowledged and some frames get lost. A changed picture is repeated twice within about 200 ms, then at the keepalive rate.
- When nothing is sent, the keyboard returns to its own effect.
- The keyboard still turns its lighting off when nobody types, even while pictures are being sent. The plugin saw no disconnect from this, so it keeps sending, and the picture should be back within a second of waking.
- Link query reply: byte 5 is 1 when the keyboard is connected. The model is at byte 10.

Frames with more than 14 colors are reduced to 14, reusing the previous frame's palette where it still fits to avoid flicker.

## Credits

Plugin structure and API headers: [openrgb-rk-r87pro](https://github.com/myxk1792/openrgb-rk-r87pro) and OpenRGB (GPL-2.0-or-later). Protocol: [better-hi75c-pro-driver](https://github.com/x0sman/better-hi75c-pro-driver), [aula-f99-noctis-signalrgb-fix](https://github.com/victormrreis/aula-f99-noctis-signalrgb-fix) and OpenRGB issue 5166.

License: GPL-2.0-or-later.
