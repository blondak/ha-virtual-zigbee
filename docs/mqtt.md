# MQTT Telemetry and Home Assistant Discovery

MQTT is an optional observability path. The direct Home Assistant REST and
WebSocket integration remains responsible for mapped entity control and
confirmed state. MQTT does not create command topics or duplicate mapped
`switch`, `light`, `sensor`, or `binary_sensor` entities.

The P4 client uses MQTT 3.1.1 with a stable client ID derived from its Ethernet
MAC address.

## Setup

1. Configure the MQTT integration and broker in Home Assistant.
2. Open **MQTT** under **Configuration** in the P4 Web UI.
3. Enter the broker host, port and optional credentials.
4. Enable TLS when required. Leave the custom CA empty for a publicly trusted
   broker, or paste the broker CA in PEM format for a private CA.
5. Keep the discovery prefix at `homeassistant` unless the Home Assistant MQTT
   integration uses another prefix.
6. Select **Save and connect**.

Home Assistant receives one device named after the configured Zigbee Mirror
device. Discovery is published when MQTT connects and whenever Home Assistant
publishes `online` to `<discovery-prefix>/status`.

The Web UI refreshes MQTT runtime status using the shared automatic-refresh
interval. Unsaved broker settings are kept as a local draft during automatic
and explicit refreshes. Navigation, logout and UI reload use the global
unsaved-changes guard; **Discard** explicitly replaces the draft with the most
recent configuration returned by P4.

## Topics

The default device identifier is derived from the P4 Ethernet MAC address. The
default base topic is:

```text
zigbee-mirror/<mac-without-separators>
```

| Topic | QoS | Retained | Purpose |
| --- | ---: | ---: | --- |
| `<base>/availability` | 1 | Yes | `online` on connect and `offline` as the MQTT last will |
| `<base>/state` | 1 | No | Current diagnostic state object |
| `<base>/events` | 0 | No | State-transition events |
| `<discovery-prefix>/device/zigbee_mirror_<mac>/config` | 1 | No | Home Assistant device discovery |

The firmware subscribes to `<discovery-prefix>/status` so discovery is
republished after Home Assistant restarts. It also republishes telemetry after
relevant runtime changes and at the configured heartbeat interval. The default
heartbeat is 60 seconds; accepted values are 10-3600 seconds.

When MQTT is disabled or reconfigured while connected, P4 publishes an empty
retained discovery payload to remove the old Home Assistant device definition,
then publishes retained `offline` availability before stopping the client.

## State Payload

```json
{
  "bridge_ready": true,
  "ha_connected": true,
  "h2_connected": true,
  "zigbee_joined": true,
  "sync_problem": false,
  "update_available": false,
  "mapping_count": 3,
  "active_endpoint_count": 3,
  "stale_endpoint_count": 0,
  "out_of_sync_count": 0,
  "uptime_seconds": 86400,
  "p4_version": "0.2.1-beta.8+g12345678",
  "h2_version": "0.2.1-beta.8+g12345678",
  "last_error": null
}
```

`bridge_ready` requires completed setup, usable Home Assistant/H2/Zigbee
connections, at least one mapping and no stale or out-of-sync On/Off endpoint.
`sync_problem` is true when a mapped On/Off endpoint has a stale H2 report or
its latest H2 state disagrees with the latest confirmed Home Assistant state.

Transition events use this shape:

```json
{"type":"h2_connection","state":"off","uptimeMs":86400123}
```

Events are emitted for bridge readiness, Home Assistant, H2 and Zigbee
connectivity, synchronization problems and update availability.

## Discovered Entities

| Entity | Type | Category/default |
| --- | --- | --- |
| Bridge ready | Connectivity binary sensor | Enabled |
| Home Assistant connection | Connectivity binary sensor | Enabled |
| H2 radio connection | Connectivity binary sensor | Enabled |
| Zigbee network | Connectivity binary sensor | Enabled |
| Synchronization problem | Problem binary sensor | Diagnostic |
| Firmware update | Update binary sensor | Diagnostic |
| Mappings | Sensor | Enabled |
| Active endpoints | Sensor | Enabled |
| Stale endpoints | Sensor | Diagnostic |
| Out-of-sync endpoints | Sensor | Diagnostic |
| P4 firmware | Sensor | Diagnostic, disabled by default |
| H2 firmware | Sensor | Diagnostic, disabled by default |
| P4 uptime | Duration sensor | Diagnostic, disabled by default |
| Last error | Sensor | Diagnostic, disabled by default |

Every component uses the retained availability topic. If the P4 loses power or
the connection drops unexpectedly, the broker publishes the `offline` last
will and Home Assistant marks the MQTT diagnostic entities unavailable.

## Configuration API

`GET /api/mqtt` returns redacted configuration, runtime status and effective
topics. `PUT /api/mqtt` accepts a complete or partial configuration object:

```json
{
  "enabled": true,
  "host": "homeassistant.local",
  "port": 1883,
  "tls": false,
  "username": "zigbee-mirror",
  "password": "write-only-password",
  "skipHostnameCheck": false,
  "discoveryPrefix": "homeassistant",
  "baseTopic": "",
  "heartbeatSeconds": 60
}
```

`password` and `caCertPem` are write-only. Omitting either value preserves the
stored secret. Sending it as `null` or an empty string removes it. Normal GET
responses expose only `passwordConfigured` and `caCertConfigured`. Configuration
backups include both secrets and must be stored securely.

The broker host is a hostname or IP address without a URI scheme. The accepted
limits are 253 characters for the host, 128 for the username, 256 for the
password, 3999 for a custom CA and 128 for each topic prefix. Topic values
cannot contain MQTT wildcards or control characters and cannot start or end
with `/`. The port range is 1-65535.

For TLS, an empty custom CA uses the ESP-IDF public CA bundle. A PEM value uses
that certificate as the trust anchor. `skipHostnameCheck` weakens server
identity verification and should only be used temporarily on a trusted local
network.

The runtime status reports `state`, `connected`, `lastError`, connection and
publish counters, connected duration, last-publish uptime and all effective
topic names. Saving configuration restarts the MQTT client asynchronously.
