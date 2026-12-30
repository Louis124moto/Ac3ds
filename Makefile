#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
#---------------------------------------------------------------------------------
TARGET      := Ac3ds
BUILD       := build
SOURCES     := src
INCLUDES    := src

APP_TITLE       := Ac3ds
APP_DESCRIPTION := Native AC1 porting research baseline for New 3DS
APP_AUTHOR      := Ac3ds contributors

#---------------------------------------------------------------------------------
# Compiler / linker options (ARM11 / New 3DS friendly)
#---------------------------------------------------------------------------------
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS  := -g -Wall -Wextra -O2 -mword-relocations -ffunction-sections -std=c11 \
           $(ARCH) -D__3DS__ -I$(CURDIR)/src -I$(LIBCTRU)/include

LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/$(TARGET).map
LIBS    := -lctru -lm

#---------------------------------------------------------------------------------
# Build targets
#---------------------------------------------------------------------------------
CFILES   := $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c))
OFILES   := $(addprefix $(BUILD)/,$(notdir $(CFILES:.c=.o)))
LIBPATHS := -L$(LIBCTRU)/lib

.PHONY: all clean cia

all: $(BUILD)/$(TARGET).3dsx

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@echo $(notdir $<)
	$(CC) -MMD -MP -MF $(BUILD)/$*.d $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OFILES)
	@echo linking $(notdir $@)
	$(CC) $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

$(BUILD)/$(TARGET).smdh: | $(BUILD)
	smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" "$(DEVKITPRO)/libctru/default_icon.png" $@

$(BUILD)/$(TARGET).3dsx: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh
	3dsxtool $< $@ --smdh=$(BUILD)/$(TARGET).smdh

cia: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh
	@command -v makerom >/dev/null 2>&1 || { echo "error: makerom not found on PATH"; exit 1; }
	makerom -f cia -o $(BUILD)/$(TARGET).cia -DAPP_ENCRYPTED=false \
		-rsf app/ac3ds.rsf -elf $(BUILD)/$(TARGET).elf \
		-icon $(BUILD)/$(TARGET).smdh -target t -exefslogo

clean:
	@echo clean ...
	@rm -rf $(BUILD)

-include $(OFILES:.o=.d)
