# Virtuální Zigbee Mirror pro TaHoma + Home Assistant

## Summary

- Postavit PlatformIO ESP-IDF projekt pro ESP32-P4-POE-ETH + ESP32-H2-Zero-M.
- ESP32-H2 bude standardní Zigbee 3.0 zařízení s více endpointy pro TaHoma Switch.
- ESP32-P4 bude Ethernet host s Vue web UI, HA WebSocket integrací, heslem chráněným přístupem a webovým flashováním P4/H2 firmware.
- Propojení P4 <-> H2 bude konfigurovatelné v P4 Web UI/API: stabilní režim `uart_gpio`, později ověřený režim `usb_serial_jtag` pro přímý USB-C kabel, pokud ho konkrétní zapojení desek dovolí.
- Podporované HA entity v MVP: `switch.*`, `light.*`, `sensor.*`, `binary_sensor.*`.
- MQTT telemetry/discovery zůstává jako pozdější diagnostická feature, ne jako hlavní HA integrace.

## Key Changes

### Firmware členění

- `esp32p4_host`: web server, Vue UI, HA WebSocket client, config storage, OTA pro P4, serial/USB flasher pro H2, konfigurovatelný runtime link.
- `esp32h2_zigbee`: ESP Zigbee SDK firmware, Zigbee endpointy, runtime UART protocol, persistent Zigbee network state.

### Zigbee endpoint typy

- `switch.*`: Zigbee OnOff endpoint, obousměrné ovládání.
- `light.*`: Zigbee dimmable light endpoint, minimálně on/off + brightness; color temperature/RGB až později.
- `binary_sensor.*`: Zigbee sensor endpoint pro stav on/off, primárně HA -> Zigbee reporting.
- `sensor.*`: Zigbee measurement endpoint pro hodnoty jako temperature, humidity, illuminance nebo battery podle HA `device_class`/unit.

### HA mirror logika

- P4 používá Home Assistant WebSocket API.
- Po připojení načte aktuální stavy přes `get_states`.
- Odebírá `state_changed` a filtruje mapované entity.
- Zigbee command z TaHoma volá příslušnou HA službu:
  - `switch.turn_on` / `switch.turn_off`.
  - `light.turn_on` / `light.turn_off` s brightness, pokud je podporovaný.
- Finální stav do Zigbee reportuje až podle potvrzeného HA stavu.
- `sensor.*` a `binary_sensor.*` jsou read-only směrem do Zigbee; TaHoma je nemá ovládat.

### Web UI na P4

- První spuštění nastaví lokální admin heslo.
- Login/session management.
- HA URL + long-lived token + test připojení.
- Konfigurace P4 <-> H2 linku: `uart_gpio` piny/baudrate a později `usb_serial_jtag` parametry.
- Načtení kompatibilních HA entit podle domén `switch`, `light`, `sensor`, `binary_sensor`.
- Správa mapování: Zigbee endpoint id, typ endpointu, zobrazovaný název, cílová HA entita.
- Validace typu mapování podle HA domény a podporovaných vlastností.
- Zigbee status, pairing/rejoin, restart H2.
- Firmware stránka pro ruční upload `.bin` souborů pro P4 i H2.

### Security model

- Jeden lokální admin účet.
- Heslo se ukládá jako salted hash.
- HA token se nevrací přes API v čitelné podobě.
- Všechny konfigurační, Zigbee a firmware endpointy vyžadují přihlášenou session.

### Firmware flash

- P4 OTA přes upload `.bin`.
- H2 flash přes P4 používá nakonfigurovaný link.
- První podporovaný režim H2 flashování je `uart_gpio`: P4 ovládá H2 `EN/RESET` a `BOOT/IO0`, přepne H2 do ROM download mode a nahraje firmware přes UART.
- Pozdější experimentální režim je `usb_serial_jtag`: P4 funguje jako USB host, H2 jako USB Serial/JTAG zařízení připojené USB-C kabelem. Ten režim vyžaduje ověřit host/device roli, VBUS a enumeraci na konkrétních Waveshare deskách.

### Later feature: MQTT telemetry/discovery

- MQTT telemetry/discovery pouze pro diagnostiku bridge: online stav, Zigbee join status, HA connection status, počet mapování, firmware verze, poslední sync/error.
- MQTT nebude vytvářet duplicitní mirror entity pro mapované HA entity.

## Test Plan

### Build

- Sestavit obě PlatformIO ESP-IDF prostředí.
- Ověřit partition layout pro P4 OTA a H2 firmware image.

### Unit/host tests

- Auth hash/session validace.
- Redakce HA tokenu v API responses.
- UART frame encode/decode.
- HA WebSocket event filtering.
- Validace mapování pro `switch`, `light`, `sensor`, `binary_sensor`.
- Převod HA state/attributes na Zigbee atributy.

### Hardware tests

- P4 web UI vyžaduje setup hesla a login.
- P4 načte z HA kompatibilní entity a uloží více mapování.
- H2 se spáruje s TaHoma jako Zigbee zařízení s více endpointy.
- `switch.*`: TaHoma command ovládá HA/Shelly switch a změny mimo TaHoma se reportují zpět.
- `light.*`: TaHoma on/off a brightness ovládá HA light; HA změny se reportují zpět.
- `binary_sensor.*`: změna v HA se projeví jako Zigbee report.
- `sensor.*`: teplota/vlhkost/osvětlení/baterie z HA se reportují do Zigbee.
- Upload P4 firmware provede OTA a po rebootu běží nová verze.
- Upload H2 firmware přes P4 `uart_gpio` flasher úspěšně nahraje H2 a vrátí ho do Zigbee režimu.
- P4 v experimentálním `usb_serial_jtag` režimu detekuje H2 přes USB-C a odmítne flash, pokud zařízení nejde enumerovat nebo přepnout do update režimu.

### Later MQTT tests

- MQTT discovery vytvoří pouze diagnostické entity bridge.
- MQTT diagnostika nemění ani neduplikuje mapované HA entity.

## Assumptions

- `light.*` MVP znamená on/off + brightness; color temperature a RGB budou pozdější rozšíření.
- `sensor.*` MVP podporuje jen běžné měřicí typy s jasným Zigbee ekvivalentem: temperature, humidity, illuminance, battery.
- `binary_sensor.*` MVP je read-only z HA do Zigbee.
- Počet nebo typ Zigbee endpointů může vyžadovat restart H2 a někdy nové párování v TaHoma.
- Firmware upload je v první verzi ruční přes web UI.
- Přímý USB-C update H2 z P4 Web UI je cílově podporovatelný, ale až po potvrzení, že konkrétní P4 USB-C port umí host režim vůči H2 a že P4 firmware umí H2 přepnout do update režimu bez externích BOOT/RESET GPIO.
- Hlavní HA integrace běží přes WebSocket API; MQTT je jen pozdější diagnostika.
