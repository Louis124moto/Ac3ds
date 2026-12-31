# Native New 3DS build (devkitARM + libctru + citro3d).
#   make            -> build/out/ac3ds.3dsx
#   make cia        -> also build/out/ac3ds.cia (needs makerom and bannertool)
#   make test       -> host and emulated-ARM11 tests of the portable core
ifeq ($(strip $(DEVKITARM)),)
ifneq ($(MAKECMDGOALS),test)
$(error "Please set DEVKITARM in your environment")
endif
endif

ifneq ($(MAKECMDGOALS),test)
TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules
endif

TARGET      := ac3ds
BUILD       := build/obj
OUTDIR      := build/out
SOURCES     := core 3ds/source
SHADERS     := 3ds/shaders
ROMFS       := build/romfs
APP_TITLE   := Ac3ds
APP_DESCRIPTION := AC1 archive and scene viewer (not the game)
APP_AUTHOR  := Ac3ds project

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -Wextra -Werror -O2 -mword-relocations -ffunction-sections -fdata-sections $(ARCH) -D__3DS__ $(INCLUDE)
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)
LIBS     := -lcitro3d -lctru -lm
LIBDIRS  := $(CTRULIB)

ifneq ($(BUILD),$(notdir $(CURDIR)))
ifneq ($(notdir $(CURDIR)),obj)

export TOPDIR := $(CURDIR)
export OUTPUT := $(CURDIR)/$(OUTDIR)/$(TARGET)
export VPATH  := $(foreach d,$(SOURCES) $(SHADERS),$(CURDIR)/$(d))
export DEPSDIR := $(CURDIR)/$(BUILD)
CFILES   := $(foreach d,$(SOURCES),$(notdir $(wildcard $(d)/*.c)))
PICAFILES := $(foreach d,$(SHADERS),$(notdir $(wildcard $(d)/*.v.pica)))
export LD := $(CC)
export OFILES_BIN := $(PICAFILES:.v.pica=.shbin.o)
export OFILES_SRC := $(CFILES:.c=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SRC)
export HFILES := $(PICAFILES:.v.pica=_shbin.h)
export INCLUDE := $(foreach d,$(SOURCES),-I$(CURDIR)/$(d)) $(foreach d,$(LIBDIRS),-I$(d)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach d,$(LIBDIRS),-L$(d)/lib)
export APP_ICON := $(CTRULIB)/default_icon.png
export _3DSXFLAGS := --smdh=$(CURDIR)/$(OUTDIR)/$(TARGET).smdh --romfs=$(CURDIR)/$(ROMFS)

.PHONY: all clean cia test
all: $(ROMFS)/demo.forge
	@mkdir -p $(BUILD) $(OUTDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# the demo scene is synthetic: generated here, contains no game data
$(ROMFS)/demo.forge: tools/make_fixture.c core/ac_util.c
	@mkdir -p $(ROMFS)
	cc -std=c11 -D_DEFAULT_SOURCE -O2 $^ -o build/make_fixture -llzo2 -lm
	build/make_fixture $@

MAKEROM ?= makerom
BANNERTOOL ?= bannertool
cia: all
	$(BANNERTOOL) makebanner -i 3ds/meta/banner.png -a 3ds/meta/silence.wav -o build/banner.bnr
	$(MAKEROM) -f cia -o $(OUTDIR)/$(TARGET).cia -target t -exefslogo -elf $(OUTPUT).elf \
		-rsf 3ds/meta/app.rsf -icon $(OUTPUT).smdh -banner build/banner.bnr -DAPP_ROMFS=$(ROMFS)

test:
	tests/run.sh

clean:
	rm -rf build

else
.PHONY: all
all: $(OUTPUT).3dsx
$(OUTPUT).3dsx: $(OUTPUT).elf $(OUTPUT).smdh
$(OFILES_SRC): $(HFILES)
$(OUTPUT).elf: $(OFILES)

%.shbin.o %_shbin.h: %.shbin
	@$(bin2o)

-include $(DEPSDIR)/*.d
endif
endif
