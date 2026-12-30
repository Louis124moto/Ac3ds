# Ac3ds - Makefile
# Reproducible build for devkitARM / libctru (3DSX + SMDH, optional CIA).

DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
LIBCTRU   ?= $(DEVKITPRO)/libctru

TARGET    ?= Ac3ds
BUILD     ?= build

APP_TITLE       := Ac3ds
APP_DESCRIPTION := Native AC1 porting research baseline for New 3DS
APP_AUTHOR      := Ac3ds contributors
APP_ICON        := app/icon.png

GIT_COMMIT ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo unknown)

PREFIX    := $(DEVKITARM)/bin/arm-none-eabi-
CC        := $(PREFIX)gcc
TOOLS_DIR := $(DEVKITPRO)/tools/bin
SMDHTOOL  := $(TOOLS_DIR)/smdhtool
TOOL_3DSX := $(TOOLS_DIR)/3dsxtool

SRCS := $(wildcard src/*.c)
OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

ELF  := $(BUILD)/$(TARGET).elf
SMDH := $(BUILD)/$(TARGET).smdh
3DSX := $(BUILD)/$(TARGET).3dsx
MAP  := $(BUILD)/$(TARGET).map

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
INCLUDES := -Isrc -I$(LIBCTRU)/include
DEFINES  := -D__3DS__ -DAC3DS_GIT_COMMIT=\"$(GIT_COMMIT)\"

CFLAGS   := -std=gnu11 -O2 -g -Wall -Wextra -mword-relocations \
            -ffunction-sections $(ARCH) $(INCLUDES) $(DEFINES)
DEPFLAGS := -MMD -MP
LDFLAGS  := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(MAP) -L$(LIBCTRU)/lib
LIBS     := -lctru -lm

.PHONY: all clean check-env cia

all: check-env $(3DSX) $(SMDH)

check-env:
	@test -x "$(CC)" || (echo "ERROR: Compiler not found at $(CC). Check DEVKITPRO/DEVKITARM." && exit 1)
	@test -d "$(LIBCTRU)/include" || (echo "ERROR: libctru not found at $(LIBCTRU). Install 3ds-dev." && exit 1)
	@test -x "$(SMDHTOOL)" || (echo "ERROR: smdhtool not found at $(SMDHTOOL). Install 3ds-dev." && exit 1)
	@test -x "$(TOOL_3DSX)" || (echo "ERROR: 3dsxtool not found at $(TOOL_3DSX). Install 3ds-dev." && exit 1)

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	@echo "[CC] $<"
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(ELF): $(OBJS)
	@echo "[LD] $@"
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(SMDH): $(APP_ICON) | $(BUILD)
	@echo "[SMDH] $@"
	$(SMDHTOOL) --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" $< $@

$(3DSX): $(ELF) $(SMDH)
	@echo "[3DSX] $@"
	$(TOOL_3DSX) $(ELF) $@ --smdh=$(SMDH)

cia: check-env $(ELF) $(SMDH)
	@command -v makerom >/dev/null 2>&1 || { echo "error: makerom not found on PATH"; exit 1; }
	makerom -f cia -o $(BUILD)/$(TARGET).cia -DAPP_ENCRYPTED=false \
		-rsf app/ac3ds.rsf -elf $(ELF) \
		-icon $(SMDH) -target t -exefslogo

clean:
	@rm -rf $(BUILD)

-include $(DEPS)
