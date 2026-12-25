# GravityRush3DS - Nintendo 3DS / 2DS homebrew prototype
# CI: the CIA packaging workflow stages ELF/SMDH inputs without copying a file onto itself.
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment.")
endif

TOPDIR ?= $(CURDIR)

# SMDH metadata must be defined before importing devkitPro's rules.
# This ensures the custom Kat icon is used by both 3DSX and CIA builds.
export APP_TITLE := Gravity Rush 3D
export APP_DESCRIPTION := A gravity adventure prototype for Nintendo 3DS
export APP_AUTHOR := Gravity Rush 3D Team
# Resolve assets from this Makefile's directory, even in the nested build/ make.
export APP_ICON := $(abspath $(dir $(firstword $(MAKEFILE_LIST)))gfx/icon.png)

include $(DEVKITARM)/3ds_rules

TARGET := GravityRush3DS
BUILD := build
SOURCES := source
DATA := data
INCLUDES := include
GRAPHICS := gfx

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -Wall -O2 -mword-relocations -ffunction-sections -fdata-sections $(ARCH)
CFLAGS += $(INCLUDE) -D__3DS__
LDFLAGS = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS := -lctru -lm
LIBDIRS := $(CTRULIB)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT := $(CURDIR)/$(TARGET)
export TOPDIR := $(CURDIR)
export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
                $(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

# Use the devkitARM compiler driver for linking (not raw ld).
export LD := $(CC)

CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export OFILES := $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export _3DSXDEPS := $(OUTPUT).smdh
export _3DSXFLAGS += --smdh=$(OUTPUT).smdh

.PHONY: all clean
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

clean:
	@rm -rf $(BUILD) $(TARGET).3dsx $(TARGET).elf $(TARGET).smdh $(TARGET).lst

else
# The first target in this nested make must build the executable, not only metadata.
.DEFAULT_GOAL := $(OUTPUT).3dsx

# Define the SMDH target explicitly so the nested build always creates
# the metadata file containing Kat's custom HOME Menu icon.
$(OUTPUT).smdh: $(APP_ICON) $(MAKEFILE_LIST)
	@smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION)" "$(APP_AUTHOR)" "$(APP_ICON)" "$@"

$(OUTPUT).3dsx: $(OUTPUT).elf $(_3DSXDEPS)

$(OUTPUT).elf: $(OFILES)

-include $(DEPSDIR)/*.d
endif
