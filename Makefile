# Ac3ds - Makefile
# Reproducible build for devkitARM / libctru / citro3d (3DSX + SMDH, optional CIA).

DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
LIBCTRU   ?= $(DEVKITPRO)/libctru
CITRO3D   ?= $(LIBCTRU)

TARGET    ?= Ac3ds
BUILD     ?= build

APP_TITLE       := Ac3ds
APP_DESCRIPTION := Native AC1 New 3DS engine & PICA200 prototype
APP_AUTHOR      := Ac3ds contributors
APP_ICON        := app/icon.png

GIT_COMMIT ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo unknown)

PREFIX    := $(DEVKITARM)/bin/arm-none-eabi-
CC        := $(PREFIX)gcc
TOOLS_DIR := $(DEVKITPRO)/tools/bin
SMDHTOOL  := $(TOOLS_DIR)/smdhtool
TOOL_3DSX := $(TOOLS_DIR)/3dsxtool
PICASSO   := $(TOOLS_DIR)/picasso
BIN2S     := $(TOOLS_DIR)/bin2s

SRCS := $(wildcard src/*.c)
OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

SHADER_NAMES := pica_tex
SHBINS       := $(foreach name,$(SHADER_NAMES),$(BUILD)/$(name).shbin)
SHBIN_HDRS   := $(foreach name,$(SHADER_NAMES),$(BUILD)/$(name)_shbin.h)
SHBIN_ASMS   := $(foreach name,$(SHADER_NAMES),$(BUILD)/$(name)_shbin.s)
SHBIN_OBJS   := $(foreach name,$(SHADER_NAMES),$(BUILD)/$(name)_shbin.o)

ELF  := $(BUILD)/$(TARGET).elf
SMDH := $(BUILD)/$(TARGET).smdh
3DSX := $(BUILD)/$(TARGET).3dsx
MAP  := $(BUILD)/$(TARGET).map

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
INCLUDES := -Isrc -I$(BUILD) -I$(LIBCTRU)/include
ifneq ($(CITRO3D),$(LIBCTRU))
INCLUDES += -I$(CITRO3D)/include
endif
DEFINES  := -D__3DS__ -DAC3DS_GIT_COMMIT=\"$(GIT_COMMIT)\"

CFLAGS   := -std=gnu11 -O2 -g -Wall -Wextra -mword-relocations \
            -ffunction-sections $(ARCH) $(INCLUDES) $(DEFINES)
ASFLAGS  := -g $(ARCH)
DEPFLAGS := -MMD -MP
LDFLAGS  := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(MAP) -L$(LIBCTRU)/lib
ifneq ($(CITRO3D),$(LIBCTRU))
LDFLAGS  += -L$(CITRO3D)/lib
endif
LIBS     := -lcitro3d -lctru -lm

.PHONY: all clean check-env cia
.SECONDARY: $(SHBINS) $(SHBIN_ASMS) $(SHBIN_HDRS)

all: check-env $(3DSX) $(SMDH)

check-env:
	@test -x "$(CC)" || (echo "ERROR: Compiler not found at $(CC). Check DEVKITPRO/DEVKITARM." && exit 1)
	@test -d "$(LIBCTRU)/include" || (echo "ERROR: libctru not found at $(LIBCTRU). Install 3ds-dev." && exit 1)
	@test -f "$(CITRO3D)/include/citro3d.h" || (echo "ERROR: citro3d.h not found at $(CITRO3D). Install 3ds-dev." && exit 1)
	@test -x "$(SMDHTOOL)" || (echo "ERROR: smdhtool not found at $(SMDHTOOL). Install 3ds-dev." && exit 1)
	@test -x "$(TOOL_3DSX)" || (echo "ERROR: 3dsxtool not found at $(TOOL_3DSX). Install 3ds-dev." && exit 1)
	@test -x "$(PICASSO)" || (echo "ERROR: picasso not found at $(PICASSO). Install 3ds-dev." && exit 1)
	@test -x "$(BIN2S)" || (echo "ERROR: bin2s not found at $(BIN2S). Install 3ds-dev." && exit 1)

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/%.shbin: shaders/%.v.pica | $(BUILD)
	@echo "[PICA] $<"
	$(PICASSO) -o $@ $<

$(BUILD)/%_shbin.s $(BUILD)/%_shbin.h: $(BUILD)/%.shbin | $(BUILD)
	$(BIN2S) -a 4 -H $(BUILD)/$*_shbin.h $< > $(BUILD)/$*_shbin.s
	@printf '\n' >> $(BUILD)/$*_shbin.s

$(BUILD)/%_shbin.o: $(BUILD)/%_shbin.s | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.c $(SHBIN_HDRS) | $(BUILD)
	@echo "[CC] $<"
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(ELF): $(OBJS) $(SHBIN_OBJS)
	@echo "[LD] $@"
	$(CC) $(LDFLAGS) $(OBJS) $(SHBIN_OBJS) $(LIBS) -o $@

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
