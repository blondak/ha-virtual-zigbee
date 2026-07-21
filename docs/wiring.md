# P4 <-> H2 Wiring

The ESP32-P4 host must be able to communicate with the ESP32-H2 during normal
runtime. The current supported path also carries application OTA data to the
resident H2 firmware.

The transport profile is stored in P4 NVS and can be changed from the Web UI or
API. UART pin numbers and port selection are currently compile-time settings;
the API reports them but does not modify them.

## Link profiles

### `uart_gpio`

This is the recommended and currently complete implementation. It gives P4 a
stable runtime transport and supports resident H2 OTA updates without BOOT/RST
control once H2 has been flashed with the OTA agent firmware.

| ESP32-P4 | ESP32-H2 | Purpose |
| --- | --- | --- |
| GPIO20 / UART TX | GPIO23 / U0RXD | P4 -> H2 runtime protocol and resident OTA |
| GPIO21 / UART RX | GPIO24 / U0TXD | H2 -> P4 runtime protocol and resident OTA |
| GND | GND | Common reference |

The boards use 3.3 V logic. TX and RX must be crossed and both boards must share
GND. Power the boards through their normal inputs; do not join their 5 V/VBUS
rails unless the power path has been deliberately verified.

The selected transport is configurable:

```json
{
  "transport": "uart_gpio"
}
```

The response from `/api/h2/link-config` includes a read-only `uart` block with
the active port, TX/RX GPIOs, configured/auto-tuned baud rate and buffer sizes.
Change the compile-time `ZM_H2_UART_*` flags in both PlatformIO projects when a
different physical pin mapping is required.

The default P4 UART mapping matches the swapped stacked-board wiring where P4
GPIO20 is wired to H2 GPIO23/U0RXD and P4 GPIO21 is wired to H2 GPIO24/U0TXD.
The default runtime baud rate is 460800; P4 probes common fallback rates
including 115200 when querying H2, so older H2 firmware remains reachable.

The first H2 firmware with this OTA agent still needs to be installed through a
normal flashing path. After that, `/api/firmware/h2` can update the H2 app over
the two UART wires. If the H2 app is corrupted badly enough that the resident
agent does not boot, recovery requires direct H2 USB/ROM flashing. P4-controlled
BOOT/RST recovery is not implemented and no default GPIOs are assigned for it.

### `usb_serial_jtag`

This is an experimental profile for a possible direct USB-C cable between P4
and H2. The source contains optional P4 USB-host initialization and read-only
device enumeration diagnostics, but the default build disables that mode.

It still depends on the physical board wiring:

- The P4 USB-C connector used for the link must be wired to an ESP32-P4 USB
  OTG peripheral and must be able to operate as USB host/DFP.
- The P4 side must provide or switch VBUS as expected by the H2 board.
- The USB-C CC role wiring must allow P4 host -> H2 device negotiation.
- The H2 must enumerate as an ESP USB Serial/JTAG device.

Even in builds that enable USB host diagnostics, the current firmware does not
implement the USB Serial/JTAG runtime protocol or an H2 USB flasher. A pure
USB-C link therefore cannot replace `uart_gpio` yet. Keep `uart_gpio` as the
runtime and OTA path; use a direct H2 USB connection for initial/recovery
flashing.
