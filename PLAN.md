# Virtual Zigbee Mirror for TaHoma and Home Assistant

Last reconciled with the repository: 2026-07-21.

## Product Goal

Build a virtual Zigbee 3.0 device from two Waveshare boards:

- ESP32-P4-POE-ETH is the Ethernet host, Home Assistant bridge, HTTP API and
  embedded Web UI.
- ESP32-H2-Zero-M is the Zigbee router and exposes mapped Home Assistant
  entities as Zigbee endpoints.

The primary use case is to let a TaHoma Switch control selected Home Assistant
entities, such as a Shelly switch, while changes made in Home Assistant or the
vendor application are reported back to Zigbee.

Home Assistant is integrated directly through its REST and WebSocket APIs.
MQTT telemetry/discovery remains an optional later diagnostics feature, not the
primary mirror transport.

## Status Definitions

- **Implemented**: present in the current P4/H2 runtime and covered by automated
  tests where practical.
- **Partial**: data model or supporting code exists, but the complete runtime or
  hardware workflow is not finished.
- **Planned**: no complete production implementation exists yet.

## Current Architecture

### ESP32-P4 host

**Implemented**

- ESP-IDF/PlatformIO firmware for Waveshare ESP32-P4-POE-ETH.
- Ethernet with DHCP as the default and optional static IPv4/custom DNS.
- Home Assistant REST requests and a persistent WebSocket state monitor with
  initial/fallback REST state loading.
- Configuration persistence in NVS for Home Assistant, mappings, network,
  setup completion and H2 transport.
- Embedded Vue 3 + Vuetify 4 Web UI built by Vite as part of the P4 build.
- Authenticated HTTP API, P4 OTA, H2 application OTA, configuration
  backup/restore, runtime diagnostics and serial log streaming.
- Build metadata in firmware versions and API responses.

### ESP32-H2 Zigbee runtime

**Implemented**

- ESP-IDF/PlatformIO firmware for Waveshare ESP32-H2-Zero-M.
- ESP Zigbee stack running as a Zigbee router.
- Persistent Zigbee network state and endpoint configuration.
- Multiple active On/Off endpoints rebuilt from the saved mapping set.
- Explicit bounded pairing, leave, rejoin/reannounce and network scan commands.
- Resident application OTA agent with SHA-256 verification and restart.
- Periodic H2 endpoint state acknowledgements for P4-side stale/synchronization
  detection.

### P4 to H2 transport

**Implemented**

- `uart_gpio` framed binary protocol with CRC, request sequence numbers,
  endpoint configuration, status/control commands, state reporting and H2 OTA.
- Default wiring: P4 UART1 TX GPIO20 to H2 RX GPIO23, P4 UART1 RX GPIO21 to H2
  TX GPIO24, plus common GND at 460800 baud.
- P4 baud probing for compatibility with older H2 firmware.
- Transport selection persisted through Web UI/API.

**Partial**

- UART port, pins and baud are reported by the API but remain compile-time
  settings rather than runtime-editable wiring fields.
- Optional P4 USB host initialization and USB device enumeration diagnostics
  exist behind a build flag.

**Planned**

- Runtime protocol and H2 flashing over a direct `usb_serial_jtag` USB-C link.
- P4-controlled H2 ROM recovery through BOOT/RESET. No GPIOs are currently
  assigned and normal H2 OTA uses the resident agent instead.

See [docs/wiring.md](docs/wiring.md) and
[docs/uart-protocol.md](docs/uart-protocol.md).

## Entity Coverage

| Home Assistant domain | Mapping/API | Active H2 endpoint | HA to Zigbee state | Zigbee to HA control | Status |
| --- | --- | --- | --- | --- | --- |
| `switch.*` | Yes | Mains Power Outlet / OnOff | Yes | On/Off | Implemented |
| `light.*` | Yes | On/Off Light | Yes | On/Off | Implemented for On/Off |
| `sensor.*` | Yes | No | No Zigbee measurement report | Read-only by design | Partial |
| `binary_sensor.*` | Yes | No | No IAS/binary report | Read-only by design | Partial |

The shared endpoint planner already maps sensor kinds to temperature, humidity,
illuminance and battery clusters and maps binary sensors to IAS Zone. The H2
runtime currently filters active endpoints to `switch` and `light`, so those
plans are not registered with the Zigbee stack yet.

Brightness parsing and Home Assistant service-call helpers exist in the shared
library, and level frame types are reserved in the wire protocol. The active H2
runtime does not register a Level Control cluster or exchange brightness state,
so brightness is not an end-to-end feature. Color temperature and RGB are also
not implemented.

## Mirror Runtime

### Home Assistant to Zigbee

**Implemented for switch/light On/Off**

1. P4 loads mapped entity states and subscribes to `state_changed` events.
2. P4 sends only confirmed Home Assistant On/Off state to H2.
3. H2 updates the corresponding Zigbee OnOff attribute and reports it to the
   coordinator.
4. H2 sends `StateApplied` immediately and periodically refreshes known state.
5. P4 exposes report age, stale state and HA/H2 synchronization in `/api/devices`
   and on the Devices page.

### Zigbee to Home Assistant

**Implemented for switch/light On/Off**

1. H2 receives an On/Off Zigbee command and updates its local attribute.
2. H2 sends a `ZigbeeCommand` frame to P4.
3. P4 resolves the endpoint mapping and calls `switch.turn_on/off` or
   `light.turn_on/off` in Home Assistant.
4. The subsequent confirmed Home Assistant state is mirrored back to Zigbee.

## Web UI

**Implemented**

- First-run admin password and session login.
- Guided Setup for Home Assistant, H2 and Zigbee readiness, with an explicit
  completion fallback for upgraded installations.
- Dashboard with bridge status and one recommended next action.
- Mapping editor that automatically loads Home Assistant entities, assigns
  endpoint IDs, infers mapping type/sensor kind and protects unsaved changes.
- Devices inspection with HA state, H2-reported state, stale/sync status and
  secondary manual On/Off control.
- H2 + Zigbee pairing/reannounce, leave confirmation, restart and advanced
  transport/network diagnostics.
- DHCP-first Network page with advanced static IPv4/DNS and restart decision.
- Firmware tabs for P4 OTA, H2 OTA and configuration backup/restore, including
  destructive-action confirmation.
- Console/Raw Diagnostics views with fullscreen log display.
- English and Czech through `vue-i18n`; browser locale detection and persisted
  manual selection.
- Vuetify light/dark/automatic theme, Standard/Advanced/Debug UI levels and a
  shared configurable automatic refresh interval.
- Responsive desktop/mobile layout, shared snackbar feedback and form dirty
  guards.

The completed UI refactoring sequence is documented in
[docs/ui-refactor-plan.md](docs/ui-refactor-plan.md).

## Security Model

**Implemented**

- One local admin account with an 8-128 character password.
- Salted PBKDF2-HMAC-SHA256 password hash stored in P4 NVS and constant-time
  hash comparison.
- Login throttling/temporary lockout and bounded in-memory sessions.
- `HttpOnly`, `SameSite=Strict` session cookie and per-session CSRF token for
  mutating API requests.
- Home Assistant token is write-only in normal API responses.
- Configuration backups contain secrets and are explicitly treated as private.
- Home Assistant HTTPS supports system CA, custom CA and explicit insecure
  modes, with separate WebSocket TLS policy.

**Known constraint**

- The P4 Web UI/API currently uses a local HTTP server. Credentials and session
  traffic therefore rely on a trusted LAN unless protected by an external TLS
  endpoint.

## Firmware and Update Paths

**Implemented**

- Root Makefile builds stable artifacts in `dist/`, including application-only
  OTA images and complete factory images.
- P4 build compiles and embeds the current Web UI.
- P4 Web UI/API accepts an application image, writes the next OTA partition and
  restarts.
- P4 sends H2 application images to the resident H2 OTA agent over
  `uart_gpio`; H2 verifies SHA-256 and restarts after success.
- Authenticated command-line OTA uploads support H2 first and P4 second.
- Firmware versions include local build date/time and trigger a Web UI reload
  prompt when the running version changes.

**Constraints**

- H2 OTA updates only the application partition. Partition-layout changes
  require a direct H2 USB/UART factory flash.
- A damaged H2 application that cannot start its resident OTA agent also
  requires direct recovery flashing.
- `usb_serial_jtag` H2 upload is not implemented.

## Verification Status

### Automated tests

**Implemented**

- Native CMake tests cover mapping validation, framed protocol/CRC, endpoint
  config payloads, OTA protocol payloads, bridge logic, configuration
  parsing/redaction, Home Assistant REST/WebSocket parsing and endpoint plans.
- Playwright covers the application shell, desktop/mobile navigation, Setup,
  mappings, dirty-state guards, preferences/i18n/theme refresh behavior,
  Network, P4/H2 firmware confirmations, backup restore, H2/Zigbee actions,
  device status and Diagnostics.
- PlatformIO build targets exist for both boards, and Makefile targets provide
  direct upload, serial monitor, factory/recovery and authenticated OTA flows.

### Hardware acceptance still required

- Repeatable clean factory installation of both boards using the documented
  wiring and setup flow.
- Multiple switch/light endpoints paired with the target TaHoma Switch.
- TaHoma On/Off commands reaching Home Assistant/Shelly and external HA/Shelly
  changes returning to the correct Zigbee endpoint.
- Endpoint-set changes followed by H2 restart and coordinator re-interview or
  re-pair behavior.
- P4 and H2 OTA from Web UI, including interruption/failure recovery.
- Long-running Ethernet, Home Assistant WebSocket, UART and Zigbee stability.

Automated tests do not replace the hardware acceptance items above.

## Known Technical Debt

- `SetupPage.vue` still uses one deprecated Vuetify `dense` grid prop and emits
  an upgrade warning during the relevant Playwright scenarios.
- The production Web UI currently produces a main JavaScript chunk of roughly
  674 kB before gzip and triggers Vite's 500 kB chunk-size warning. Route/page
  code splitting has not been introduced because the application still uses a
  single lightweight hash-navigation shell rather than Vue Router.
- Embedded authentication/session primitives are tested indirectly through the
  Web UI and API behavior but do not yet have isolated host-side unit tests.
- Hardware/TaHoma acceptance is manual and has no automated hardware-in-loop
  test harness.

## Prioritized Roadmap

1. **Hardware acceptance and stabilization**
   - Execute and record the complete two-board/TaHoma acceptance matrix.
   - Fix any endpoint discovery, reporting destination or reconnect issues.
   - Verify OTA failure handling and document recovery procedures.

2. **Native `binary_sensor` endpoints**
   - Register an appropriate IAS Zone/binary endpoint on H2.
   - Extend the runtime state payload and HA-to-Zigbee reporting.
   - Define supported Home Assistant device classes and TaHoma behavior.

3. **Native measurement `sensor` endpoints**
   - Register temperature, humidity, illuminance and battery clusters.
   - Add numeric value/unit conversion, validation and Zigbee reports.
   - Surface unsupported values and out-of-range conversions clearly.

4. **Light brightness**
   - Register Level Control/dimmable-light behavior on H2.
   - Activate level command/state payloads and HA brightness service calls.
   - Preserve confirmed-state reporting and synchronization semantics.

5. **Optional USB-C P4 to H2 transport**
   - Verify the physical P4 USB OTG port, host role, VBUS and H2 enumeration.
   - Implement a USB Serial/JTAG runtime driver before enabling the profile by
     default.
   - Implement and recoverably test H2 flashing over USB.

6. **Optional MQTT telemetry/discovery**
   - Publish bridge availability, HA/Zigbee status, mapping count, firmware
     versions and last synchronization/error information.
   - Do not create duplicate mirror entities for mapped Home Assistant entities.

7. **Further hardening**
   - Add automated coverage for embedded auth/session primitives.
   - Remove the remaining Vuetify deprecation warning and evaluate page-level
     code splitting for the Web UI bundle.
   - Decide whether native HTTPS or a documented reverse-proxy pattern is
     required for deployments outside a trusted LAN.
   - Define a production P4 OTA validation/rollback policy.

## Product Constraints and Assumptions

- Typical installations use approximately 1-15 mappings, mostly configured
  during initial installation.
- Dashboard is the default page; Devices is primarily for inspection.
- DHCP is the default network path.
- Pairing is explicit and never starts automatically at an arbitrary time.
- Changing the endpoint set requires rebuilding H2 endpoints and may require a
  coordinator re-interview or re-pair.
- `sensor` and `binary_sensor` are intended to be read-only from Home Assistant
  toward Zigbee.
- MQTT remains secondary to the direct Home Assistant integration.
