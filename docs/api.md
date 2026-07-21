# P4 Local API Contract

`GET /api/health` and `GET /api/auth/status` are available before login. Most
other API endpoints require an authenticated admin session. Mutating application
endpoints also require the `X-CSRF-Token` value returned by setup/login/status.

## Auth

- `POST /api/auth/setup`
- `POST /api/auth/login`
- `POST /api/auth/logout`
- `GET /api/auth/status`

## Configuration

- `GET /api/health`
- `GET /api/config`
- `PUT /api/config`
- `GET /api/config/backup`
- `PUT /api/mappings`
- `GET /api/h2/link-config`
- `PUT /api/h2/link-config`
- `GET /api/h2/status`
- `GET /api/network`
- `PUT /api/network`
- `GET /api/mqtt`
- `PUT /api/mqtt`
- `GET /api/p4/usb-mode`
- `PUT /api/p4/usb-mode`
- `GET /api/p4/usb/devices`
- `GET /api/p4/logs`
- `GET /api/p4/logs/events`
- `POST /api/p4/restart`

`/api/config` persists the local bridge configuration in P4 NVS. Responses use
the shape `{"setupRequired":bool,"config":{...}}`; the Home Assistant token is
write-only and is returned only as `ha.tokenConfigured`. `config.setupCompleted`
records that the first-run wizard reached its final step. `setupRequired` remains
true until this flag is set and the Home Assistant URL and token are configured.
`PUT /api/config` accepts partial updates:

```json
{
  "deviceName": "Zigbee Mirror",
  "setupCompleted": true,
  "ha": {
    "url": "http://homeassistant.local:8123",
    "connectAddress": "192.168.1.50",
    "token": "long-lived-access-token",
    "tlsMode": "system",
    "webSocketTlsMode": "inherit",
    "skipCertCommonNameCheck": false
  }
}
```

If `setupCompleted` is omitted, the stored value is preserved. Installations and
backups created before this field was introduced default to `false`; the web UI
can explicitly mark an upgraded, already configured installation as complete.

If `ha.token` is omitted, the stored token is preserved. Sending
`{"ha":{"tokenConfigured":false}}` clears it.

`GET /api/config/backup` returns a downloadable configuration archive with the
bridge config, H2 link transport, network config and MQTT config. Unlike the
normal configuration endpoints,
the backup includes secret material such as the Home Assistant token and custom
CA certificates and the MQTT password, so it should be treated as a private
file. The web UI restore flow applies the backup through the normal
`/api/config`, `/api/h2/link-config`, `/api/network` and `/api/mqtt` save
endpoints.

`ha.connectAddress` is optional. When set, the P4 opens the TCP/TLS connection
to that address instead of resolving the hostname from `ha.url`, but it still
sends the original hostname in the HTTP `Host` header. For HTTPS with normal
hostname validation, the original hostname is also used for certificate hostname
verification. The URL scheme comes from `ha.url`; the port comes from
`connectAddress` when specified, otherwise from `ha.url`. Valid examples are
`192.168.1.50`, `192.168.1.50:8123`, `ha-gateway.local`, `fd00::50`, and
`[fd00::50]:8123`.

For HTTPS Home Assistant instances, `ha.tlsMode` controls server certificate
verification:

- `system` uses the ESP-IDF certificate bundle for public CA certificates.
- `custom_ca` uses `ha.caCertPem` as a PEM-encoded CA or self-signed
  certificate. If `ha.caCertPem` is omitted, the stored certificate is
  preserved. Sending `{"ha":{"caCertConfigured":false}}` clears it.
- `insecure` disables server certificate verification and is intended only for
  local debugging or temporary recovery.

`ha.webSocketTlsMode` controls only the Home Assistant `/api/websocket` WSS
connection used for live state updates. The default `inherit` uses `ha.tlsMode`.
It may also be set to `system`, `custom_ca`, or `insecure` so REST API calls can
keep strict verification while WSS is temporarily allowed to connect without
certificate verification.

`ha.skipCertCommonNameCheck` skips hostname/CN validation while still allowing
certificate-chain validation in `system` or `custom_ca` mode.

`/api/mappings` persists the Zigbee endpoint plan in P4 NVS. `PUT` accepts
either a bare mapping array or an object wrapper and returns
`{"mappings":[...],"validation":{"ok":bool,"message":string}}`. Current mappings
are also returned as `config.mappings` by `GET /api/config`.

```json
{
  "mappings": [
    {
      "endpointId": 1,
      "domain": "switch",
      "sensorKind": "generic",
      "name": "Demo switch",
      "entityId": "switch.demo"
    }
  ]
}
```

Mappings are validated for endpoint range, duplicate endpoint ids, duplicate
entity ids, supported domains, and matching `entityId` domain prefixes before
they are saved.

After a successful `PUT`, the P4 also attempts to push the endpoint config to
the H2 over the active `uart_gpio` runtime link. Save remains successful if the
H2 is offline or another transport is active; the response includes `h2Sync`
with `attempted`, `skipped`, `ok`, `restartRequired`, `restartScheduled`,
`sequence`, `restartSequence`, `mappingCount`, `statusCode`, `err`,
`restartErr`, `message`, and `restartMessage`.

`/api/h2/link-config` stores the selected P4 <-> H2 transport in P4 NVS. The
available profiles are returned in `supportedTransports`. The default build
exposes `uart_gpio` for direct UART/GPIO wiring; builds with P4 USB host runtime
enabled may also expose `usb_serial_jtag` for a direct USB-C host/device link.
The selected H2 transport also updates the lower-level P4 USB role as needed.
Responses include the active UART wiring block for `uart_gpio`; the default P4
mapping is UART1 with TX on GPIO20 and RX on GPIO21, matching P4 GPIO20 ->
H2 GPIO23/U0RXD and P4 GPIO21 <- H2 GPIO24/U0TXD.

`/api/p4/usb-mode` is the lower-level P4 USB role API kept for diagnostics and
backward compatibility. It stores the selected P4 USB role in P4 NVS. The
default mode is `device_serial_jtag`; `host_h2_serial_jtag` is returned in
`supportedModes` only when the firmware was built with P4 USB host runtime
enabled. Responses include `mode`, `activeMode`, `requiresRestart`,
`hostInstalled`, and `supportedModes`; switching the active USB role is applied
on the next P4 restart. When `host_h2_serial_jtag` is active at boot, the P4
installs the ESP-IDF USB Host stack for the USB OTG port.

`/api/p4/usb/devices` returns the current P4 USB host diagnostic state. When the
host stack is inactive it returns `hostInstalled:false` and an empty `devices`
array. When active, it returns the USB Host library device/client counts and the
enumerated devices with address, speed, VID/PID, class/subclass/protocol,
interface count, power, and cached manufacturer/product/serial strings where
available. This endpoint is read-only and is intended to verify whether the H2
USB Serial/JTAG device is physically present on the P4 USB OTG port.

`/api/h2/status` queries the running H2 firmware over the active runtime UART
agent. When `uart_gpio` is active and the H2 responds, it returns
`reachable:true`, H2 firmware name/version/build timestamp, ESP-IDF version,
uptime, OTA-agent state, and the P4 UART configuration used for the query. The
UART block reports the active auto-tuned `baud`, `activeBaud`, the build
`configuredBaud`, and the candidate `autotuneBauds`. If
the active transport is not `uart_gpio`, the P4 UART runtime is inactive, or the
H2 does not answer, the endpoint still returns HTTP 200 with `reachable:false`
and a diagnostic `message`.

`GET /api/network` returns the stored Ethernet configuration and read-only P4
network diagnostics for the active Ethernet interface:

```json
{
  "ok": true,
  "status": {
    "ok": true,
    "interface": {
      "present": true,
      "up": true,
      "name": "en0",
      "hostname": "zigbee-mirror"
    },
    "ethernet": {
      "started": true,
      "linkUp": true,
      "ipv4Ready": true,
      "readyState": "ready",
      "mac": "aa:bb:cc:dd:ee:ff"
    },
    "ipv4": {
      "address": "192.168.1.42",
      "netmask": "255.255.255.0",
      "gateway": "192.168.1.1"
    },
    "dns": {
      "main": "192.168.1.1",
      "backup": null,
      "fallback": null
    }
  },
  "config": {
    "ok": true,
    "restartRequired": false,
    "config": {
      "mode": "static",
      "hostname": "zigbee-mirror",
      "ipv4": {
        "address": "192.168.1.42",
        "netmask": "255.255.255.0",
        "gateway": "192.168.1.1"
      },
      "dns": {
        "main": "192.168.1.1",
        "backup": "1.1.1.1",
        "fallback": "8.8.8.8"
      }
    }
  }
}
```

`PUT /api/network` persists Ethernet settings in P4 NVS. It accepts the same
`config` object, or the config object as the request root. Supported modes are
`dhcp` and `static`. Static mode requires `ipv4.address`, `ipv4.netmask`, and
`ipv4.gateway`. DNS values are optional IPv4 addresses. Saved network changes
are applied on the next P4 restart.

`GET /api/p4/logs?since=0&limit=120` returns the recent in-memory P4 web log
buffer. `GET /api/p4/logs/events?since=0` opens a Server-Sent Events stream for
new log entries; `Last-Event-ID` is also accepted as the resume sequence.

`POST /api/p4/restart` schedules a P4 restart and returns
`{"ok":true,"restart":true}` before closing the connection.

`GET /api/mqtt` returns the redacted broker configuration, connection state,
publish/connection counters and effective availability, state, event and
discovery topics. `PUT /api/mqtt` accepts partial broker configuration and
restarts the MQTT client asynchronously. The MQTT password and custom CA are
write-only: omitting them preserves the stored value, while `null` or an empty
string removes it. See [mqtt.md](mqtt.md) for the request shape, topic schema,
discovered entities and TLS behavior.

The response shape is:

```json
{
  "ok": true,
  "config": {
    "enabled": true,
    "host": "mqtt.local",
    "port": 8883,
    "tls": true,
    "username": "zigbee-mirror",
    "passwordConfigured": true,
    "caCertConfigured": false,
    "skipHostnameCheck": false,
    "discoveryPrefix": "homeassistant",
    "baseTopic": "",
    "heartbeatSeconds": 60
  },
  "status": {
    "state": "connected",
    "connected": true,
    "lastError": null,
    "reconnectCount": 1,
    "publishCount": 12,
    "connectedUptimeMs": 42000,
    "lastPublishUptimeMs": 123456,
    "deviceId": "zigbee_mirror_aabbccddeeff",
    "effectiveBaseTopic": "zigbee-mirror/aabbccddeeff",
    "availabilityTopic": "zigbee-mirror/aabbccddeeff/availability",
    "stateTopic": "zigbee-mirror/aabbccddeeff/state",
    "eventsTopic": "zigbee-mirror/aabbccddeeff/events",
    "discoveryTopic": "homeassistant/device/zigbee_mirror_aabbccddeeff/config"
  }
}
```

`connectedUptimeMs` is the duration of the current connection.
`lastPublishUptimeMs` is the P4 monotonic uptime at the most recent successful
enqueue. Runtime states currently include `disabled`, `waiting_network`,
`connecting`, `connected`, `disconnected`, `error`, `restarting`, and
`disabling`.

## Home Assistant

- `POST /api/ha/connect-test`
- `GET /api/ha/entities?domain=switch`
- `GET /api/ha/entities?domain=light`
- `GET /api/ha/entities?domain=sensor`
- `GET /api/ha/entities?domain=binary_sensor`
- `GET /api/devices`
- `POST /api/devices`

`POST /api/ha/connect-test` verifies the stored Home Assistant URL and
long-lived access token by calling the HA REST API root. It returns:

```json
{
  "configured": true,
  "connected": true,
  "status": 200,
  "bodyBytes": 35,
  "request": {
    "url": "http://192.168.1.50:8123/api/",
    "usesConnectAddress": true,
    "hostHeader": "homeassistant.local:8123",
    "tlsCommonName": "homeassistant.local",
    "connectHost": "192.168.1.50",
    "connectPort": 8123,
    "addrType": "inet"
  },
  "transport": {
    "socketErrno": 0,
    "socketError": null,
    "espTlsError": 0,
    "espTlsErrorName": null,
    "tlsCode": 0,
    "tlsFlags": 0
  },
  "message": "Home Assistant API reachable."
}
```

`GET /api/ha/entities?domain=...` fetches Home Assistant `/api/states`, filters
entities by the selected domain, and returns display metadata for the mapping
editor. Use `domain=all` to return every supported mapping domain from one
Home Assistant request:

```json
{
  "ok": true,
  "domain": "sensor",
  "count": 1,
  "sourceBodyBytes": 12048,
  "parsedObjects": 42,
  "matchedObjects": 1,
  "entities": [
    {
      "entityId": "sensor.living_room_temperature",
      "name": "Living room temperature",
      "state": "21.4",
      "domain": "sensor",
      "deviceClass": "temperature",
      "unit": "C",
      "sensorKind": "temperature"
    }
  ]
}
```

Supported domains are `all`, `switch`, `light`, `sensor`, and `binary_sensor`.
Sensor entities include inferred `sensorKind` values used by the Zigbee
endpoint planner.

`GET /api/devices` returns the saved mappings with current Home Assistant state
lookups for state-capable mappings. `switch`, `light`, `sensor`, and
`binary_sensor` mappings are state-capable; only `switch` and `light` are
controllable from this endpoint.

Switch and light entries also include the last On/Off state reported by H2:

```json
{
  "zigbee": {
    "supported": true,
    "reported": true,
    "state": "on",
    "on": true,
    "sequence": 50012,
    "reportedAtUptimeMs": 123456,
    "ageMs": 1200,
    "stale": false,
    "synchronized": true,
    "source": "state_applied"
  }
}
```

`reportedAtUptimeMs` is based on P4 monotonic uptime, while `ageMs` is directly
usable by clients. `synchronized` compares the fresh H2 report with the HA
state. It is `null` when H2 has not reported, the report is stale, or HA state
is unavailable. Older H2 firmware remains compatible and produces
`reported: false`.

`POST /api/devices` accepts:

```json
{
  "entityId": "switch.demo",
  "state": "on"
}
```

`state` may be `on`/`off`, `true`/`false`, or `1`/`0`. The P4 maps the entity
back to its endpoint and calls the corresponding Home Assistant service.

## Zigbee

- `POST /api/zigbee?action=pair`
- `POST /api/zigbee?action=scan`
- `POST /api/zigbee?action=leave`
- `POST /api/zigbee?action=rejoin`
- `POST /api/h2/restart`

`GET /api/h2/status` reports the H2 runtime agent state. When reachable, the
response includes `endpointConfig.count` and `endpointConfig.revision`, showing
how many endpoint mappings the H2 has accepted over UART. It also includes a
`zigbee` block with the H2 Zigbee role and runtime state. `activeEndpoint` is
the first registered endpoint for compatibility; `activeEndpointCount` and
`activeEndpoints` report the full set of Zigbee endpoints registered in the
running H2 stack:

```json
{
  "zigbee": {
    "role": "router",
    "routingEnabled": true,
    "started": true,
    "joined": false,
    "restartRequired": false,
    "waitingForConfig": false,
    "activeEndpoint": 1,
    "activeEndpointCount": 2,
    "activeEndpoints": [1, 2],
    "commandsReceived": 0,
    "pairingRequested": false,
    "pairingActive": false,
    "pairingWindowSeconds": 180,
    "pairingRemainingSeconds": 0,
    "factoryNew": true,
    "panId": 0,
    "channel": 0,
    "shortAddress": 0,
    "lastSignal": 0,
    "lastStatus": 0,
    "lastSignalName": "none",
    "lastStatusName": "none",
    "lastEvent": "no Zigbee signal yet",
    "scan": {
      "active": false,
      "channelMask": 134215680,
      "channelMaskHex": "0x07fff800",
      "duration": 5,
      "startedMs": 0,
      "completedMs": 0,
      "status": 0,
      "statusName": "none",
      "lastEvent": "no scan yet",
      "networkCount": 0,
      "networks": []
    }
  }
}
```

The H2 firmware currently starts the ESP Zigbee stack as a router. It waits for
at least one `switch` or `light` mapping, then registers mapped `switch.*`
entities as Zigbee Mains Power Outlet / OnOff endpoints and mapped `light.*`
entities as Zigbee On/Off Light endpoints. `sensor` and `binary_sensor`
mappings remain pending until their native Zigbee endpoint implementations are
added.
It does not start network steering automatically;
`POST /api/zigbee?action=pair` sends an explicit 180 second pairing request to
H2. H2 cancels network steering when the window expires. The Zigbee coordinator
still needs permit-join enabled separately in Home Assistant/ZHA/Zigbee2MQTT.
During the pairing window, H2 keeps retrying network steering after transient
failures and reports the latest BDB commissioning status in `zigbee.lastEvent`.

If H2 reports `zigbee.restartRequired:true`, `POST /api/zigbee?action=pair` and
`POST /api/zigbee?action=rejoin` return `409 Conflict` and the H2 rejects the
UART command. Restart or power-cycle H2 first so the Zigbee endpoint table is
rebuilt before network steering starts.

`POST /api/h2/restart` sends the H2 UART `restart` command and returns after
H2 ACKs the request. It requires the `uart_gpio` H2 transport. When endpoint
mapping sync changes an already running Zigbee stack, P4 schedules this H2
restart automatically and reports it in `h2Sync.restartScheduled`.

`POST /api/zigbee?action=scan` sends a diagnostic active-scan command to H2 over
the UART runtime link. The command scans Zigbee channels 11-26 and stores the
latest results in `zigbee.scan`. Each discovered network reports `panIdHex`,
`extendedPanId`, `channel`, `permitJoining`, `routerCapacity`, and
`endDeviceCapacity`; this distinguishes "H2 hears no network" from "a network
is visible but currently does not allow this router to join".

`POST /api/zigbee?action=leave` asks H2 to leave/reset the current Zigbee
network state. `POST /api/zigbee?action=rejoin` either announces the already
joined device on its current network or opens a bounded reconnect pairing
window when H2 is not joined. The aliases `disconnect` and `reconnect` are also
accepted for `leave` and `rejoin`.

The `lastSignal*`, `lastStatus*`, and `lastEvent` fields are diagnostics for
failed joins. If the UI shows `Pair state` as closed immediately after pressing
Pair, check these fields for the latest Zigbee stack result.

If P4 has mappings saved but H2 reports no accepted endpoint config or
`waitingForConfig`, `GET /api/h2/status` attempts to resync the saved mappings
before returning the latest H2 status.

## Firmware

- `GET /api/update`
- `PUT /api/update`
- `POST /api/update`
- `GET /api/ota/status`
- `POST /api/ota/p4`
  - Body: raw ESP-IDF application image bytes.
  - Content-Type: `application/octet-stream`.
  - Use `firmware.bin`, not `firmware.factory.bin`.
  - On success the P4 sets the uploaded OTA partition as the next boot target
    and restarts.
- `POST /api/firmware/h2`
  - Body: raw ESP-IDF H2 application image bytes.
  - Content-Type: `application/octet-stream`.
  - Uses the configured `/api/h2/link-config` transport.
  - `uart_gpio` streams the image to the resident H2 OTA agent over the framed
    runtime UART protocol. P4 sends `begin`, `chunk`, and `end` control frames,
    waits for an ACK after each command, verifies the final SHA-256 on H2, and
    the H2 restarts itself after a successful upload.
  - This OTA path updates only the H2 app image. If the H2 partition layout
    changes, flash `partitions.h2.bin` at `0x8000` once over USB/UART or use
    the full factory image.
  - `usb_serial_jtag` upload is still pending; the P4 can currently report USB
    device diagnostics, but it does not yet implement an ESP USB Serial/JTAG
    flasher.

`GET /api/update` returns the selected channel, automatic-check preference,
active operation/phase/progress, current component versions and the most recent
verified manifest. `available.p4.updateAvailable` and
`available.h2.updateAvailable` identify which component needs installation.
`installSupported` and `installBlocker` expose whether the active H2 transport
can complete the H2-first transaction.

`PUT /api/update` persists update settings in P4 NVS:

```json
{
  "channel": "stable",
  "automaticChecks": true
}
```

The supported channels are `stable` and `beta`. Changing the channel discards
the cached manifest so it cannot be installed under the wrong policy.

`POST /api/update` starts an asynchronous operation and returns HTTP 202:

```json
{ "action": "check" }
```

or:

```json
{ "action": "install" }
```

An authenticated recovery client may explicitly reinstall or downgrade both
components to the currently verified manifest version:

```json
{ "action": "install", "force": true }
```

Only one operation may run at a time. The client polls `GET /api/update` while
`busy` is true. Installation verifies the ECDSA-signed manifest and streams
each artifact with signed size and SHA-256 checks. H2 is installed first and
must restart with the target version before P4 is written and restarted.
Forced installation bypasses only version ordering and reinstalls both H2 and
P4; it does not bypass signature, channel, HTTPS, size, hash or target health
checks. Online H2 installation currently requires the `uart_gpio` transport.
