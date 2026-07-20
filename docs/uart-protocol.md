# P4 <-> H2 UART Protocol

Frames use a small binary envelope:

```text
SOF      1 byte   0x7e
VERSION  1 byte   0x01
TYPE     1 byte
SEQ      2 bytes  little endian
LEN      2 bytes  little endian payload length
PAYLOAD  LEN bytes
CRC      2 bytes  CRC-16/CCITT over VERSION..PAYLOAD
```

## Frame types

| Type | Name | Direction |
| --- | --- | --- |
| 1 | Hello | both |
| 2 | EndpointConfig | P4 -> H2 |
| 3 | SetOnOff | P4 -> H2 |
| 4 | SetLevel | P4 -> H2 |
| 5 | StateReport | P4 -> H2 |
| 6 | ZigbeeCommand | H2 -> P4 |
| 7 | Status | both |
| 8 | Error | both |
| 9 | Control | P4 -> H2 |
| 10 | StateApplied | H2 -> P4 |

The current runtime uses `EndpointConfig`, `StateReport`, `StateApplied`,
`ZigbeeCommand`, `Status`/`Error`, and `Control`. `SetOnOff` and `SetLevel` are
reserved frame types and are not used by the current P4/H2 runtime.

## ZigbeeCommand payload

`ZigbeeCommand` carries commands received by the H2 Zigbee endpoint back to the
P4 host. For On/Off endpoints it uses the shared OnOff payload:

```text
endpoint_id: u8
on: u8          0=off, non-zero=on
```

The P4 maps this to the configured Home Assistant entity and calls
`/api/services/<domain>/turn_on` or `/api/services/<domain>/turn_off`.

## StateReport payload

`StateReport` carries the confirmed Home Assistant On/Off state from P4 to H2.
The H2 applies it to the active Zigbee On/Off attribute and reports the value to
the Zigbee network when joined. It uses the same shared OnOff payload:

```text
endpoint_id: u8
on: u8          0=off, non-zero=on
```

## StateApplied payload

`StateApplied` confirms the On/Off value currently held by an H2 Zigbee
endpoint. H2 sends it immediately after applying a `StateReport`, and repeats
known endpoint values periodically so P4 can detect stale reports. Commands
received from the Zigbee coordinator are also represented by their
`ZigbeeCommand` frame and refresh the same P4-side state cache.

```text
endpoint_id: u8
on: u8          0=off, non-zero=on
```

For the immediate confirmation, H2 preserves the sequence number of the
corresponding `StateReport`. Periodic refreshes use an H2-generated sequence.

## EndpointConfig payload

```text
count: u8
repeated count times:
  endpoint_id: u8
  domain: u8        1=switch, 2=light, 3=sensor, 4=binary_sensor
  sensor_kind: u8   0=generic, 1=temperature, 2=humidity, 3=illuminance, 4=battery
  name_len: u8
  entity_len: u8
  name: bytes
  entity_id: bytes
```

The H2 validates endpoint ids and domain/entity consistency before applying a
new endpoint config.

On the current H2 runtime, control mappings create Zigbee On/Off endpoints:
`domain=1` (`switch`) is exposed as a mains power outlet and `domain=2`
(`light`) is exposed as an on/off light. Sensor domains are accepted in the
stored config but are not registered as active Zigbee endpoints yet.

The H2 replies with a `Status` frame using the same sequence id. Successful
application uses status code `6` (`EndpointConfigApplied`). Rejected configs use
an `Error` frame with status code `255` and a human-readable reason.

The latest accepted endpoint config is persisted in H2 NVS and loaded before
the Zigbee runtime starts, so an H2-only restart does not leave the router
waiting for P4 to send mappings again.

The H2 partition table must include ESP Zigbee NVRAM partitions: `zb_storage`
and `zb_fct`. The P4-to-H2 OTA path updates only the app image, so a partition
layout change requires a one-time direct flash of the H2 partition table or a
full factory image.

## Status payload

```text
code: u8
message_len: u8
message: bytes
```

Known status codes:

| Code | Name |
| --- | --- |
| 1 | Booted |
| 2 | ZigbeeJoined |
| 3 | ZigbeeLeft |
| 4 | PairingStarted |
| 5 | PairingStopped |
| 6 | EndpointConfigApplied |
| 255 | Error |

## H2 info response payload

`Control` command `info` returns a `Status` frame whose payload starts with the
OTA info response fields and may include runtime extensions. Current H2 firmware
appends:

```text
endpoint_count: u8
endpoint_config_revision: u32
zigbee_role_len: u8
zigbee_role: bytes      "router" on the H2 Zigbee runtime
zigbee_routing_enabled: u8
zigbee_started: u8
zigbee_joined: u8
zigbee_restart_required: u8
zigbee_waiting_for_config: u8
zigbee_endpoint_id: u8    first active endpoint, kept for compatibility
zigbee_commands_received: u32
zigbee_pairing_requested: u8
zigbee_pairing_active: u8
zigbee_pairing_window_s: u16
zigbee_pairing_remaining_s: u16
zigbee_factory_new: u8
zigbee_pan_id: u16
zigbee_channel: u8
zigbee_short_address: u16
zigbee_last_signal: u32
zigbee_last_status: u32
zigbee_last_signal_name_len: u8
zigbee_last_signal_name: bytes
zigbee_last_status_name_len: u8
zigbee_last_status_name: bytes
zigbee_last_event_len: u8
zigbee_last_event: bytes
zigbee_scan_active: u8
zigbee_scan_channel_mask: u32
zigbee_scan_duration: u8
zigbee_scan_started_ms: u32
zigbee_scan_completed_ms: u32
zigbee_scan_status: u32
zigbee_scan_status_name_len: u8
zigbee_scan_status_name: bytes
zigbee_scan_last_event_len: u8
zigbee_scan_last_event: bytes
zigbee_scan_network_count: u8
zigbee_scan_networks: repeated {
  pan_id: u16
  extended_pan_id: u8[8]
  channel: u8
  permit_joining: u8
  router_capacity: u8
  end_device_capacity: u8
}
zigbee_active_endpoint_count: u8
zigbee_active_endpoints: repeated {
  endpoint_id: u8
}
```

Older H2 images may omit the runtime extension; the P4 parser accepts both
formats. Newer diagnostic suffixes are appended after the scan result block.

## Control commands

Control payloads start with a command byte. H2 replies with an ACK payload using
the same sequence id.

| Command | Name | Direction |
| --- | --- | --- |
| 0x01 | ping | P4 -> H2 |
| 0x02 | info | P4 -> H2 |
| 0x20 | begin OTA | P4 -> H2 |
| 0x21 | chunk OTA | P4 -> H2 |
| 0x22 | end OTA | P4 -> H2 |
| 0x23 | abort OTA | P4 -> H2 |
| 0x30 | zigbee_pair | P4 -> H2 |
| 0x31 | restart | P4 -> H2 |
| 0x32 | zigbee_scan | P4 -> H2 |
| 0x33 | zigbee_leave | P4 -> H2 |
| 0x34 | zigbee_rejoin | P4 -> H2 |

`zigbee_pair` starts Zigbee network steering only when the H2 Zigbee stack is
already started. Payload:

```text
command: u8 = 0x30
window_seconds: u16
```

Older one-byte payloads are accepted as the default 180 second window. If no
endpoint config has been synced yet, H2 rejects the command instead of arming a
future automatic join. H2 schedules `esp_zb_bdb_cancel_steering()` when the
window expires.

`restart` asks the H2 runtime agent to ACK the command and then call
`esp_restart()` after a short delay. H2 rejects the command while an OTA write
is active.

`zigbee_scan` asks H2 to run an ESP Zigbee active scan and report the result in
the next `info` response. It is intended for diagnosing `BDB NO_NETWORK`
pairing failures.

```text
command: u8 = 0x32
channel_mask: u32
scan_duration: u8
```

Older one-byte payloads are accepted and use the firmware defaults.

`zigbee_leave` asks H2 to leave/reset the current Zigbee network state, cancel
any active pairing window, and require pairing again:

```text
command: u8 = 0x33
```

`zigbee_rejoin` asks H2 to reconnect. If H2 is already joined it schedules a
device announcement on the current network; if it is not joined it starts a
bounded pairing window like `zigbee_pair`:

```text
command: u8 = 0x34
window_seconds: u16
```

Older one-byte `zigbee_rejoin` payloads are accepted as the default 180 second
window.
