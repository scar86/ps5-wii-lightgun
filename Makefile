# make test / make host / make ps5 (needs PS5_PAYLOAD_SDK) / make probe-run PS5_HOST=ip
BUILD := build
CORE := src/wiimote.c src/pointer.c src/config.c src/engine.c
APP := $(CORE) src/output.c src/web.c src/main.c
HDRS := $(wildcard src/*.h) $(BUILD)/page_html.h
HOSTCC ?= clang
HOSTFLAGS := -std=c11 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -I$(BUILD)
PS5_PORT ?= 9021

.PHONY: all test host ps5 check-ps5 run probe-run clean

all: test host

$(BUILD):
	mkdir -p $@

# The calibration page, as a C string literal.
$(BUILD)/page_html.h: src/page.html | $(BUILD)
	sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/' $< > $@

test: tests/test_core.c tests/test_web.c tests/usb_fake.c tests/test_app.py $(APP) $(HDRS) | $(BUILD)
	$(HOSTCC) $(HOSTFLAGS) -fsanitize=address,undefined tests/test_core.c $(CORE) -lm -o $(BUILD)/test_core
	$(BUILD)/test_core
	$(HOSTCC) $(HOSTFLAGS) -fsanitize=address,undefined tests/test_web.c src/web.c -o $(BUILD)/test_web
	$(BUILD)/test_web
	$(HOSTCC) $(HOSTFLAGS) -fsanitize=address,undefined $(APP) tests/usb_fake.c -lm -o $(BUILD)/test_app
	cd $(BUILD) && timeout 30 python3 -I ../tests/test_app.py ./test_app

host: $(APP) src/usb_linux.c $(HDRS) | $(BUILD)
	$(HOSTCC) $(HOSTFLAGS) $(APP) src/usb_linux.c -lm -o $(BUILD)/ps5-wii-lightgun-host
	$(HOSTCC) $(HOSTFLAGS) -DGM_PROBE $(APP) src/usb_linux.c -lm -o $(BUILD)/ps5-wii-lightgun-probe-host

# Compile-only check against the SDK headers; needs no linker or built SDK.
SDK_SRC ?= $(HOME)/github/ps5-payload-sdk
check-ps5: $(BUILD)/page_html.h
	for f in $(APP) src/usb_ps5.c; do \
	  $(HOSTCC) -target x86_64-sie-ps5 -nostdinc -isystem $$($(HOSTCC) -print-resource-dir)/include \
	    -isystem $(SDK_SRC)/include/freebsd -isystem $(SDK_SRC)/include \
	    -D__PROSPERO__ -I$(BUILD) -Wall -Wextra -Werror -fsyntax-only $$f || exit 1; \
	done

ps5: $(BUILD)/ps5-wii-lightgun.elf $(BUILD)/ps5-wii-lightgun-probe.elf
PS5_CC = $(if $(PS5_PAYLOAD_SDK),$(PS5_PAYLOAD_SDK)/bin/prospero-clang,$(error set PS5_PAYLOAD_SDK))
PS5_LIBS := -lSceUserService -lSceSystemService

$(BUILD)/ps5-wii-lightgun.elf: $(APP) src/usb_ps5.c $(HDRS) | $(BUILD)
	$(PS5_CC) -O2 -Wall -Wextra -Werror -I$(BUILD) $(APP) src/usb_ps5.c $(PS5_LIBS) -o $@

$(BUILD)/ps5-wii-lightgun-probe.elf: $(APP) src/usb_ps5.c $(HDRS) | $(BUILD)
	$(PS5_CC) -O2 -Wall -Wextra -Werror -I$(BUILD) -DGM_PROBE $(APP) src/usb_ps5.c $(PS5_LIBS) -o $@

# Send to the elfldr payload; its output comes back on the same connection.
probe-run: $(BUILD)/ps5-wii-lightgun-probe.elf
	socat -t 60 - TCP:$(PS5_HOST):$(PS5_PORT) < $<

run: $(BUILD)/ps5-wii-lightgun.elf
	socat -t 600 - TCP:$(PS5_HOST):$(PS5_PORT) < $<

clean:
	rm -rf $(BUILD)

# make open-range RANGE_URL=http://<pc>:8080/
open-range: | $(BUILD)
	$(PS5_CC) -O2 -Wall -Wextra -Werror -DRANGE_URL='"$(RANGE_URL)"' src/open_range.c -lSceSystemService -lSceUserService -o $(BUILD)/open-range.elf
