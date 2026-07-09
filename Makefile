PIO ?= pio
H2_DIR := firmware/h2
P4_DIR := firmware/p4
H2_ENV := waveshare_esp32_h2_zero_m
P4_ENV := waveshare_esp32_p4_poe_eth
DIST_DIR := dist
H2_IMAGE := $(H2_DIR)/.pio/build/$(H2_ENV)/firmware.bin
H2_FACTORY_IMAGE := $(H2_DIR)/.pio/build/$(H2_ENV)/firmware.factory.bin
H2_PARTITIONS_IMAGE := $(H2_DIR)/.pio/build/$(H2_ENV)/partitions.bin
P4_IMAGE := $(P4_DIR)/.pio/build/$(P4_ENV)/firmware.bin
P4_FACTORY_IMAGE := $(P4_DIR)/.pio/build/$(P4_ENV)/firmware.factory.bin
H2_DIST_IMAGE := $(DIST_DIR)/firmware.h2.bin
H2_DIST_FACTORY_IMAGE := $(DIST_DIR)/firmware.h2.factory.bin
H2_DIST_PARTITIONS_IMAGE := $(DIST_DIR)/partitions.h2.bin
P4_DIST_IMAGE := $(DIST_DIR)/firmware.p4.bin
P4_DIST_FACTORY_IMAGE := $(DIST_DIR)/firmware.p4.factory.bin
CURL ?= curl
PYTHON ?= python3
ESPTOOL ?= $(HOME)/.platformio/penv/bin/python -m esptool
P4_FLASH_BAUD ?= 460800
PORT ?= /dev/serial/by-id/usb-1a86_USB_Single_Serial_5C37245458-if00
OTA_SCHEME ?= http
OTA_HOST ?= $(IP)
OTA_BASE_URL := $(OTA_SCHEME)://$(OTA_HOST)
OTA_CURL_FLAGS ?= --fail-with-body --show-error --location --connect-timeout 5 --max-time 600
BUILD_CACHE_DIR ?= .build-cache
BUILD_IF_CHANGED := $(PYTHON) firmware/scripts/build_if_changed.py
FORCE_REBUILD_ARG := $(if $(filter 1 true yes,$(FORCE_REBUILD)),--force,)
COMMON_FIRMWARE_INPUTS := firmware/scripts lib/zigbee_mirror
H2_FIRMWARE_INPUTS := $(COMMON_FIRMWARE_INPUTS) $(H2_DIR)
P4_FIRMWARE_INPUTS := $(COMMON_FIRMWARE_INPUTS) $(P4_DIR) web/p4
H2_FIRMWARE_INPUT_ARGS := $(foreach input,$(H2_FIRMWARE_INPUTS),--input $(input))
P4_FIRMWARE_INPUT_ARGS := $(foreach input,$(P4_FIRMWARE_INPUTS),--input $(input))

ifdef PORT
UPLOAD_PORT := --upload-port $(PORT)
MONITOR_PORT := --port $(PORT)
endif

.PHONY: all h2 p4 build-h2 build-p4 dist dist-h2 dist-p4 upload-h2 upload-p4 factory-upload-p4 recovery-upload-p4 ota-upload ota-upload-h2 ota-upload-p4 check-ota-host check-port erase-h2 erase-p4 erase-upload-h2 erase-upload-p4 monitor-h2 monitor-p4 clean clean-h2 clean-p4 clean-dist

all: h2 p4

h2: build-h2

p4: build-p4

build-h2:
	$(BUILD_IF_CHANGED) --name h2 --stamp $(BUILD_CACHE_DIR)/h2.json $(FORCE_REBUILD_ARG) $(H2_FIRMWARE_INPUT_ARGS) --output $(H2_IMAGE) --output $(H2_FACTORY_IMAGE) --output $(H2_PARTITIONS_IMAGE) -- $(PIO) run -d $(H2_DIR)
	mkdir -p $(DIST_DIR)
	cp $(H2_IMAGE) $(H2_DIST_IMAGE)
	cp $(H2_FACTORY_IMAGE) $(H2_DIST_FACTORY_IMAGE)
	cp $(H2_PARTITIONS_IMAGE) $(H2_DIST_PARTITIONS_IMAGE)
	@echo "H2 firmware image: $(H2_DIST_IMAGE)"
	@echo "H2 factory image: $(H2_DIST_FACTORY_IMAGE)"
	@echo "H2 partition table: $(H2_DIST_PARTITIONS_IMAGE)"

build-p4:
	$(BUILD_IF_CHANGED) --name p4 --stamp $(BUILD_CACHE_DIR)/p4.json $(FORCE_REBUILD_ARG) $(P4_FIRMWARE_INPUT_ARGS) --output $(P4_IMAGE) --output $(P4_FACTORY_IMAGE) -- $(PIO) run -d $(P4_DIR)
	mkdir -p $(DIST_DIR)
	cp $(P4_IMAGE) $(P4_DIST_IMAGE)
	cp $(P4_FACTORY_IMAGE) $(P4_DIST_FACTORY_IMAGE)
	@echo "P4 firmware image: $(P4_DIST_IMAGE)"
	@echo "P4 factory image: $(P4_DIST_FACTORY_IMAGE)"

dist: dist-h2 dist-p4

dist-h2: build-h2

dist-p4: build-p4

upload-h2:
	$(PIO) run -d $(H2_DIR) -t upload $(UPLOAD_PORT)

upload-p4:
	$(PIO) run -d $(P4_DIR) -t upload $(UPLOAD_PORT)

factory-upload-p4: build-p4 check-port
	$(ESPTOOL) --chip esp32p4 --port $(PORT) --baud $(P4_FLASH_BAUD) --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 16MB 0x0 $(P4_FACTORY_IMAGE)

recovery-upload-p4: build-p4 check-port
	$(ESPTOOL) --chip esp32p4 --port $(PORT) --baud $(P4_FLASH_BAUD) --before default_reset --after no_reset erase_flash
	$(ESPTOOL) --chip esp32p4 --port $(PORT) --baud $(P4_FLASH_BAUD) --before no_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 16MB 0x0 $(P4_FACTORY_IMAGE)

ota-upload: dist check-ota-host
	@echo "Uploading H2 OTA image to $(OTA_BASE_URL)/api/firmware/h2"
	$(CURL) $(OTA_CURL_FLAGS) -H "Content-Type: application/octet-stream" -H "X-Firmware-Name: firmware.h2.bin" --data-binary "@$(H2_DIST_IMAGE)" "$(OTA_BASE_URL)/api/firmware/h2"
	@printf '\n'
	@echo "Uploading P4 OTA image to $(OTA_BASE_URL)/api/ota/p4"
	$(CURL) $(OTA_CURL_FLAGS) -H "Content-Type: application/octet-stream" -H "X-Firmware-Name: firmware.p4.bin" --data-binary "@$(P4_DIST_IMAGE)" "$(OTA_BASE_URL)/api/ota/p4"
	@printf '\n'

ota-upload-h2: dist-h2 check-ota-host
	@echo "Uploading H2 OTA image to $(OTA_BASE_URL)/api/firmware/h2"
	$(CURL) $(OTA_CURL_FLAGS) -H "Content-Type: application/octet-stream" -H "X-Firmware-Name: firmware.h2.bin" --data-binary "@$(H2_DIST_IMAGE)" "$(OTA_BASE_URL)/api/firmware/h2"
	@printf '\n'

ota-upload-p4: dist-p4 check-ota-host
	@echo "Uploading P4 OTA image to $(OTA_BASE_URL)/api/ota/p4"
	$(CURL) $(OTA_CURL_FLAGS) -H "Content-Type: application/octet-stream" -H "X-Firmware-Name: firmware.p4.bin" --data-binary "@$(P4_DIST_IMAGE)" "$(OTA_BASE_URL)/api/ota/p4"
	@printf '\n'

check-ota-host:
	@if [ -z "$(strip $(OTA_HOST))" ]; then \
		echo "Usage: make ota-upload IP=<p4-api-ip>"; \
		echo "       make ota-upload-h2 IP=<p4-api-ip>"; \
		echo "       make ota-upload-p4 IP=<p4-api-ip>"; \
		echo "Set OTA_SCHEME=https or OTA_HOST=<host[:port]> if needed."; \
		exit 2; \
	fi

check-port:
	@if [ -z "$(strip $(PORT))" ]; then \
		echo "Usage: make factory-upload-p4 PORT=/dev/ttyACM1"; \
		echo "       make recovery-upload-p4 PORT=/dev/ttyACM1"; \
		exit 2; \
	fi

erase-h2:
	$(PIO) run -d $(H2_DIR) -t erase $(UPLOAD_PORT)

erase-p4:
	$(PIO) run -d $(P4_DIR) -t erase $(UPLOAD_PORT)

erase-upload-h2:
	$(PIO) run -d $(H2_DIR) -t erase -t upload $(UPLOAD_PORT)

erase-upload-p4:
	$(PIO) run -d $(P4_DIR) -t erase -t upload $(UPLOAD_PORT)

monitor-h2:
	$(PIO) device monitor -d $(H2_DIR) $(MONITOR_PORT)

monitor-p4:
	$(PIO) device monitor -d $(P4_DIR) $(MONITOR_PORT)

clean: clean-h2 clean-p4

clean-h2:
	$(PIO) run -d $(H2_DIR) -t clean

clean-p4:
	$(PIO) run -d $(P4_DIR) -t clean

clean-dist:
	rm -f $(H2_DIST_IMAGE) $(H2_DIST_FACTORY_IMAGE) $(H2_DIST_PARTITIONS_IMAGE) $(P4_DIST_IMAGE) $(P4_DIST_FACTORY_IMAGE)
