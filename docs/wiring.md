# P4 <-> H2 Wiring

The ESP32-P4 host must be able to communicate with the ESP32-H2 during normal
runtime and should also be able to put the H2 into a firmware update mode for
web-based H2 flashing.

The wiring is intentionally a runtime configuration item. The P4 firmware should
ship with sane defaults, then store the selected H2 link profile in NVS and allow
it to be changed from the Web UI/API.

## Link profiles

### `uart_gpio`

This is the recommended first implementation because it gives the P4 a stable
runtime transport and supports resident H2 OTA updates without BOOT/RST control
once the H2 has been flashed with the OTA agent firmware.

| ESP32-P4 | ESP32-H2 | Purpose |
| --- | --- | --- |
| GPIO20 / UART TX | GPIO23 / U0RXD | P4 -> H2 runtime protocol and resident OTA |
| GPIO21 / UART RX | GPIO24 / U0TXD | H2 -> P4 runtime protocol and resident OTA |
| GPIO output | EN/RESET | Optional recovery/reset control |
| GPIO output | BOOT/IO0 | Optional ROM download recovery control |
| GND | GND | Common reference |

Configurable fields:

```json
{
  "transport": "uart_gpio",
  "uart": {
    "port": 1,
    "txGpio": 20,
    "rxGpio": 21,
    "baud": 460800,
    "flashBaud": 460800
  },
  "resetGpio": -1,
  "bootGpio": -1,
  "activeLowReset": true,
  "activeLowBoot": true
}
```

The default P4 UART mapping matches the swapped stacked-board wiring where P4 GPIO20 is
wired to H2 GPIO23/U0RXD and P4 GPIO21 is wired to H2 GPIO24/U0TXD. The default
runtime baud rate is 460800; the P4 probes common fallback rates including 115200
when querying the H2, so older H2 firmware remains reachable. If the two P4 wires
are physically swapped, only `txGpio` and `rxGpio` need to be swapped in the P4
firmware build flags.

The first H2 firmware with this OTA agent still needs to be installed through a
normal flashing path. After that, `/api/firmware/h2` can update the H2 app over
the two UART wires. If the H2 app is corrupted badly enough that the resident
agent does not boot, recovery still requires USB/ROM flashing or optional
BOOT/RST wiring.

### `usb_serial_jtag`

This is a possible later profile for a direct USB-C cable between P4 and H2.
The local ESP-IDF configuration indicates that the P4 target supports USB
OTG/host and the H2 target supports USB Serial/JTAG, so the software stack can
be designed for it.

It still depends on the physical board wiring:

- The P4 USB-C connector used for the link must be wired to an ESP32-P4 USB
  OTG peripheral and must be able to operate as USB host/DFP.
- The P4 side must provide or switch VBUS as expected by the H2 board.
- The USB-C CC role wiring must allow P4 host -> H2 device negotiation.
- The H2 must enumerate as an ESP USB Serial/JTAG device.

Configurable fields:

```json
{
  "transport": "usb_serial_jtag",
  "usb": {
    "vid": 12346,
    "pid": 4097,
    "interface": 0,
    "flashBaud": 460800
  },
  "resetGpio": -1,
  "bootGpio": -1
}
```

With a pure USB-C link, reset/boot control may not be available through ordinary
GPIOs. In that case H2 firmware upload can work only if one of these is true:

- the P4 USB host code can trigger the ESP ROM USB Serial/JTAG download mode,
- the H2 is manually placed into bootloader mode,
- the H2 runs a resident firmware update agent that accepts updates over the
  normal runtime protocol.

For the first hardware bring-up, keep `uart_gpio` as the stable path and treat
`usb_serial_jtag` as an experimental profile until the P4 can enumerate the H2
over a direct USB-C cable.
