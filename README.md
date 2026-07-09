# Zigbee Home Assistant Mirror

Firmware workspace for a virtual Zigbee device built from:

- Waveshare ESP32-P4-POE-ETH as the Ethernet, Web UI and Home Assistant bridge.
- Waveshare ESP32-H2-Zero-M as the Zigbee radio/device.

The MVP mirrors selected Home Assistant entities to Zigbee endpoints so a TaHoma
Switch can see and control them as ordinary Zigbee devices.

## Current implementation status

This repository currently contains the working implementation layer:

- Shared C++ model for supported Home Assistant domains.
- Shared UART frame protocol for P4 <-> H2 traffic.
- Shared bridge logic for mapping Zigbee commands to Home Assistant service calls.
- Native CMake tests for the shared code.
- PlatformIO subprojects for P4 and H2 firmware.
- P4 HTTP API, network/HA configuration and Vue setup/debug UI.
- P4 Web UI/API first-run admin password, session cookie login and CSRF
  protection for mutating API requests.
- P4 to H2 runtime UART link with H2 OTA and endpoint config sync.
- H2 persists the latest endpoint config and P4 can resync it during status
  checks if H2 restarts independently.
- H2 OTA partition layout includes ESP Zigbee NVRAM partitions (`zb_storage`,
  `zb_fct`).
- H2 ESP Zigbee runtime configured as a Zigbee router.
- First H2 Zigbee endpoint implementation for the first mapped `switch` entity
  as a Zigbee Mains Power Outlet / On/Off endpoint.
- Explicit Zigbee pairing control from the P4 UI with a bounded 180 second
  window; H2 does not automatically join an open network at an arbitrary time.
- P4 Home Assistant WebSocket state monitor with initial/fallback REST polling
  and P4-to-H2 On/Off state reports for On/Off-capable mapped entities.
- H2-to-P4 Zigbee On/Off command forwarding to Home Assistant `switch`/`light`
  service calls.

Multi-endpoint H2 runtime registration, native `light`, `sensor` and
`binary_sensor` Zigbee endpoints, and richer endpoint coverage are the next
implementation stages.

## Layout

```text
firmware/p4/      ESP32-P4 host PlatformIO project
firmware/h2/      ESP32-H2 Zigbee PlatformIO project
lib/              shared portable C++ library
tests/native/     native tests for shared logic
docs/             implementation notes and API contracts
PLAN.md           agreed product/implementation plan
```

## Native verification

PlatformIO is not required for the shared-code tests:

```sh
cmake -S . -B /tmp/zigbee-mirror-build
cmake --build /tmp/zigbee-mirror-build
/tmp/zigbee-mirror-build/native_tests
```

## PlatformIO builds

The firmware projects are intentionally split because the two boards have
different targets and partition layouts.

```sh
pio run -d firmware/p4
pio run -d firmware/h2
```

Recommended build targets are exposed through the root `Makefile`:

```sh
make build-p4
make build-h2
```

These targets copy the OTA application images into `dist/` as stable filenames:

```text
dist/firmware.p4.bin
dist/firmware.h2.bin
dist/firmware.h2.factory.bin
dist/partitions.h2.bin
```

The same images can be uploaded over the P4 HTTP API. The H2 firmware is sent
through the P4 bridge to the resident H2 OTA agent, so `IP` is the P4 API
address:

```sh
make ota-upload IP=192.168.1.50
make ota-upload-h2 IP=192.168.1.50
make ota-upload-p4 IP=192.168.1.50
```

These targets log in to the P4 web API first and prompt for the P4 UI password
when no password is provided. If the interactive password is wrong, the prompt
allows up to three attempts. For non-interactive use:

```sh
OTA_PASSWORD='admin-password' make ota-upload IP=192.168.1.50
make ota-upload-p4 IP=192.168.1.50 PASSWORD='admin-password'
```

For HTTPS P4 URLs with an untrusted local certificate, add `OTA_SCHEME=https`
and `OTA_INSECURE=1`.

`ota-upload` uploads H2 first and P4 second because a successful P4 OTA schedules
a P4 restart.

P4-to-H2 OTA updates only the H2 application image. If the H2 partition layout
changes, connect to the H2 USB/UART port once and flash the partition table too:

```sh
make upload-h2 PORT=/dev/ttyACM0
```

The current H2 layout requires the Zigbee NVRAM partitions `zb_storage` and
`zb_fct`. A boot log containing `Failed to find zb_storage partition` means the
physical H2 still has an older partition table and cannot be fixed by H2 OTA
alone.

Each firmware build embeds build metadata. The ESP-IDF app version uses the
format `0.1.0+YYYYMMDD.HHMMSS`, and the P4 API also exposes the full local ISO
timestamp in `/api/health` and `/api/ota/status`.

The P4 build runs `web/p4` through Vite before compiling firmware, converts the
generated `dist/` files into C++ assets, and embeds them into the app image.
Use `ZM_SKIP_WEBUI_BUILD=1 pio run -d firmware/p4` only for a fallback page when
Node.js dependencies are not available.

The local `pio` executable must have a working PlatformIO Python environment.
If it fails with `ModuleNotFoundError: No module named 'platformio'`, reinstall
or repair PlatformIO before building firmware.
