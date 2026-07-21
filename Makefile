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
CONFIG_LOCAL ?= config.local.mk
-include $(CONFIG_LOCAL)
H2_PORT ?=
P4_PORT ?=
OTA_SCHEME ?= http
OTA_HOST ?= $(IP)
OTA_BASE_URL := $(OTA_SCHEME)://$(OTA_HOST)
OTA_CURL_FLAGS ?= --fail-with-body --show-error --location --connect-timeout 5 --max-time 600
OTA_TIMEOUT ?= 600
OTA_PASSWORD ?= $(PASSWORD)
OTA_INSECURE ?=
BUILD_CACHE_DIR ?= .build-cache
BUILD_IF_CHANGED := $(PYTHON) firmware/scripts/build_if_changed.py
FORCE_REBUILD_ARG := $(if $(filter 1 true yes,$(FORCE_REBUILD)),--force,)
COMMON_FIRMWARE_INPUTS := VERSION firmware/scripts lib/zigbee_mirror
H2_FIRMWARE_INPUTS := $(COMMON_FIRMWARE_INPUTS) $(H2_DIR)
P4_FIRMWARE_INPUTS := $(COMMON_FIRMWARE_INPUTS) $(P4_DIR) web/p4
H2_FIRMWARE_INPUT_ARGS := $(foreach input,$(H2_FIRMWARE_INPUTS),--input $(input))
P4_FIRMWARE_INPUT_ARGS := $(foreach input,$(P4_FIRMWARE_INPUTS),--input $(input))
OTA_UPLOAD_INSECURE_ARG := $(if $(filter 1 true yes,$(OTA_INSECURE)),--insecure,)

export OTA_PASSWORD

H2_SERIAL_PORT := $(strip $(if $(PORT),$(PORT),$(H2_PORT)))
P4_SERIAL_PORT := $(strip $(if $(PORT),$(PORT),$(P4_PORT)))
H2_UPLOAD_PORT := $(if $(H2_SERIAL_PORT),--upload-port $(H2_SERIAL_PORT),)
P4_UPLOAD_PORT := $(if $(P4_SERIAL_PORT),--upload-port $(P4_SERIAL_PORT),)
H2_MONITOR_PORT := $(if $(H2_SERIAL_PORT),--port $(H2_SERIAL_PORT),)
P4_MONITOR_PORT := $(if $(P4_SERIAL_PORT),--port $(P4_SERIAL_PORT),)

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
	$(PIO) run -d $(H2_DIR) -t upload $(H2_UPLOAD_PORT)

upload-p4:
	$(PIO) run -d $(P4_DIR) -t upload $(P4_UPLOAD_PORT)

factory-upload-p4: build-p4 check-port
	$(ESPTOOL) --chip esp32p4 --port $(P4_SERIAL_PORT) --baud $(P4_FLASH_BAUD) --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 16MB 0x0 $(P4_FACTORY_IMAGE)

recovery-upload-p4: build-p4 check-port
	$(ESPTOOL) --chip esp32p4 --port $(P4_SERIAL_PORT) --baud $(P4_FLASH_BAUD) --before default_reset --after no_reset erase_flash
	$(ESPTOOL) --chip esp32p4 --port $(P4_SERIAL_PORT) --baud $(P4_FLASH_BAUD) --before no_reset --after hard_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 16MB 0x0 $(P4_FACTORY_IMAGE)

ota-upload: dist check-ota-host
	@$(PYTHON) firmware/scripts/ota_upload.py --base-url "$(OTA_BASE_URL)" --timeout "$(OTA_TIMEOUT)" $(OTA_UPLOAD_INSECURE_ARG) --h2-image "$(H2_DIST_IMAGE)" --p4-image "$(P4_DIST_IMAGE)"
	@printf '\n'

ota-upload-h2: dist-h2 check-ota-host
	@$(PYTHON) firmware/scripts/ota_upload.py --base-url "$(OTA_BASE_URL)" --timeout "$(OTA_TIMEOUT)" $(OTA_UPLOAD_INSECURE_ARG) --h2-image "$(H2_DIST_IMAGE)"
	@printf '\n'

ota-upload-p4: dist-p4 check-ota-host
	@$(PYTHON) firmware/scripts/ota_upload.py --base-url "$(OTA_BASE_URL)" --timeout "$(OTA_TIMEOUT)" $(OTA_UPLOAD_INSECURE_ARG) --p4-image "$(P4_DIST_IMAGE)"
	@printf '\n'

check-ota-host:
	@if [ -z "$(strip $(OTA_HOST))" ]; then \
		echo "Usage: make ota-upload IP=<p4-api-ip>"; \
		echo "       make ota-upload-h2 IP=<p4-api-ip>"; \
		echo "       make ota-upload-p4 IP=<p4-api-ip>"; \
		echo "Set PASSWORD=<p4-ui-password>, export OTA_PASSWORD, or enter the password when prompted."; \
		echo "Set OTA_SCHEME=https or OTA_HOST=<host[:port]> if needed."; \
		echo "Set OTA_INSECURE=1 for HTTPS with an untrusted P4 certificate."; \
		exit 2; \
	fi

check-port:
	@if [ -z "$(strip $(P4_SERIAL_PORT))" ]; then \
		echo "Usage: make factory-upload-p4 P4_PORT=/dev/ttyACM1"; \
		echo "       make recovery-upload-p4 P4_PORT=/dev/ttyACM1"; \
		echo "       PORT=/dev/ttyACM1 can still be used as a common override."; \
		exit 2; \
	fi

erase-h2:
	$(PIO) run -d $(H2_DIR) -t erase $(H2_UPLOAD_PORT)

erase-p4:
	$(PIO) run -d $(P4_DIR) -t erase $(P4_UPLOAD_PORT)

erase-upload-h2:
	$(PIO) run -d $(H2_DIR) -t erase -t upload $(H2_UPLOAD_PORT)

erase-upload-p4:
	$(PIO) run -d $(P4_DIR) -t erase -t upload $(P4_UPLOAD_PORT)

monitor-h2:
	$(PIO) device monitor -d $(H2_DIR) $(H2_MONITOR_PORT)

monitor-p4:
	$(PIO) device monitor -d $(P4_DIR) $(P4_MONITOR_PORT)

clean: clean-h2 clean-p4

clean-h2:
	$(PIO) run -d $(H2_DIR) -t clean

clean-p4:
	$(PIO) run -d $(P4_DIR) -t clean

clean-dist:
	rm -f $(H2_DIST_IMAGE) $(H2_DIST_FACTORY_IMAGE) $(H2_DIST_PARTITIONS_IMAGE) $(P4_DIST_IMAGE) $(P4_DIST_FACTORY_IMAGE)
