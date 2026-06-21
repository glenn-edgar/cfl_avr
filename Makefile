# cfl_avr — Linux-native test build.
#
# Verifies the engine logic on x86_64 before any AVR cross-compile.
# The AVR build will be a separate Makefile target using avr-gcc + the
# AVR32SD32 toolchain.

CC      = gcc
CFLAGS  = -std=c11 -Os -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS =

RUNTIME_SRC = runtime/cfl_engine.c

BUILD_DIR = build

HEARTBEAT_BIN = $(BUILD_DIR)/heartbeat_test
HEARTBEAT_SRC = tests/heartbeat/main.c tests/heartbeat/heartbeat_module.c

STATE_MACHINE_BIN = $(BUILD_DIR)/state_machine_test
STATE_MACHINE_SRC = tests/state_machine/main.c tests/state_machine/state_machine_module.c

WHILE_VERIFY_BIN = $(BUILD_DIR)/while_verify_test
WHILE_VERIFY_SRC = tests/while_verify/main.c tests/while_verify/while_verify_module.c

INIT_TERM_BIN = $(BUILD_DIR)/init_term_test
INIT_TERM_SRC = tests/init_term/main.c tests/init_term/init_term_module.c

ISR_EVENTS_BIN = $(BUILD_DIR)/isr_events_test
ISR_EVENTS_SRC = tests/isr_events/main.c tests/isr_events/isr_events_module.c

.PHONY: all clean test

all: $(HEARTBEAT_BIN) $(STATE_MACHINE_BIN) $(WHILE_VERIFY_BIN) $(INIT_TERM_BIN) $(ISR_EVENTS_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(HEARTBEAT_BIN): $(HEARTBEAT_SRC) $(RUNTIME_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(HEARTBEAT_SRC) $(RUNTIME_SRC)

$(STATE_MACHINE_BIN): $(STATE_MACHINE_SRC) $(RUNTIME_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(STATE_MACHINE_SRC) $(RUNTIME_SRC)

$(WHILE_VERIFY_BIN): $(WHILE_VERIFY_SRC) $(RUNTIME_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(WHILE_VERIFY_SRC) $(RUNTIME_SRC)

$(INIT_TERM_BIN): $(INIT_TERM_SRC) $(RUNTIME_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(INIT_TERM_SRC) $(RUNTIME_SRC)

$(ISR_EVENTS_BIN): $(ISR_EVENTS_SRC) $(RUNTIME_SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(ISR_EVENTS_SRC) $(RUNTIME_SRC)

test: $(HEARTBEAT_BIN) $(STATE_MACHINE_BIN) $(WHILE_VERIFY_BIN) $(INIT_TERM_BIN) $(ISR_EVENTS_BIN)
	@echo "=== heartbeat ==="
	./$(HEARTBEAT_BIN)
	@echo ""
	@echo "=== state_machine ==="
	./$(STATE_MACHINE_BIN)
	@echo ""
	@echo "=== while_verify ==="
	./$(WHILE_VERIFY_BIN)
	@echo ""
	@echo "=== init_term ==="
	./$(INIT_TERM_BIN)
	@echo ""
	@echo "=== isr_events ==="
	./$(ISR_EVENTS_BIN)

clean:
	rm -rf $(BUILD_DIR)

# ---------------------------------------------------------------------------
# DSL codegen — regenerate module tables from the LuaJIT specs in dsl/examples/.
# Output lands in dsl/generated/ (gitignored). Files use "../../include/...",
# which resolves from that two-deep directory.
# ---------------------------------------------------------------------------
LUAJIT    ?= luajit
DSL_DIR    = dsl
DSL_OUT    = $(DSL_DIR)/generated
DSL_SPECS  = $(wildcard $(DSL_DIR)/examples/*.lua)

.PHONY: dsl
dsl:
	@mkdir -p $(DSL_OUT)
	@for spec in $(DSL_SPECS); do \
	  name=$$(basename $$spec .lua); \
	  $(LUAJIT) $(DSL_DIR)/gen.lua $$spec $(DSL_OUT)/$${name}_module.c; \
	done

# ---------------------------------------------------------------------------
# AVR cross build — ATmega328P / Arduino Nano (CH340), flashed via bootloader.
# ---------------------------------------------------------------------------
AVR_MCU     = atmega328p
AVR_FCPU    = 16000000UL
AVR_CC      = avr-gcc
AVR_OBJCOPY = avr-objcopy
AVR_SIZE    = avr-size
AVR_FLAGS   = -mmcu=$(AVR_MCU) -DF_CPU=$(AVR_FCPU) -Os -Wall -Wextra \
              -Iinclude -ffunction-sections -fdata-sections
AVR_LDFLAGS = -mmcu=$(AVR_MCU) -Wl,--gc-sections
AVR_PORT   ?= /dev/ttyUSB0
AVR_BAUD   ?= 57600

# Shared board-support layer + engine, linked into every AVR test app.
AVR_BOARD_SRC = runtime/cfl_engine.c runtime/cfl_board_atmega328.c

# Per-app object list = app main + the shared board sources. Each app is one
# runtime/cfl_main_<app>_avr.c file providing only its module table + user fns.
$(BUILD_DIR)/heartbeat_avr.elf:     runtime/cfl_main_heartbeat_avr.c     $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/state_machine_avr.elf: runtime/cfl_main_state_machine_avr.c $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/while_verify_avr.elf:  runtime/cfl_main_while_verify_avr.c  $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/init_term_avr.elf:     runtime/cfl_main_init_term_avr.c     $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/isr_events_avr.elf:    runtime/cfl_main_isr_events_avr.c    $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/adc_monitor_avr.elf:   runtime/cfl_main_adc_monitor_avr.c   $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/button_avr.elf:        runtime/cfl_main_button_avr.c        $(AVR_BOARD_SRC) | $(BUILD_DIR)
$(BUILD_DIR)/pwm_avr.elf:           runtime/cfl_main_pwm_avr.c           $(AVR_BOARD_SRC) | $(BUILD_DIR)

# Generic recipes: $^ picks up the per-app prerequisites declared above.
$(BUILD_DIR)/%_avr.elf:
	$(AVR_CC) $(AVR_FLAGS) $(AVR_LDFLAGS) -o $@ $(filter %.c,$^)
	$(AVR_SIZE) $@

$(BUILD_DIR)/%_avr.hex: $(BUILD_DIR)/%_avr.elf
	$(AVR_OBJCOPY) -O ihex -R .eeprom $< $@

.PHONY: heartbeat-avr state-machine-avr while-verify-avr init-term-avr isr-events-avr adc-monitor-avr button-avr pwm-avr avr-all
heartbeat-avr:     $(BUILD_DIR)/heartbeat_avr.hex
state-machine-avr: $(BUILD_DIR)/state_machine_avr.hex
while-verify-avr:  $(BUILD_DIR)/while_verify_avr.hex
init-term-avr:     $(BUILD_DIR)/init_term_avr.hex
isr-events-avr:    $(BUILD_DIR)/isr_events_avr.hex
adc-monitor-avr:   $(BUILD_DIR)/adc_monitor_avr.hex
button-avr:        $(BUILD_DIR)/button_avr.hex
pwm-avr:           $(BUILD_DIR)/pwm_avr.hex
avr-all: heartbeat-avr state-machine-avr while-verify-avr init-term-avr isr-events-avr adc-monitor-avr button-avr pwm-avr

# Flash over the Arduino/Optiboot bootloader. -D: page-erase as we write
# (bootloaders can't full-chip-erase); -V: skip the verify readback (the CH340
# desyncs it though the write is fine). Drain the port first if avrdude can't
# sync on the app's serial backlog. e.g.:
#   make flash-state_machine AVR_PORT=/dev/ttyUSB0 AVR_BAUD=57600
flash-%: $(BUILD_DIR)/%_avr.hex
	avrdude -c arduino -p $(AVR_MCU) -P $(AVR_PORT) -b $(AVR_BAUD) -D -V \
		-U flash:w:$<:i
