#-------------------------------------------------------------------------------
# GamePad check (read only), devkitPPC + wut + libmocha: make -> kopatch-gamepad.wuhb (make DEFS=-DKB_TEST for the emulator)
#-------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/wut/share/wut_rules


TARGET      := kopatch-gamepad
BUILD       := build
SOURCES     := source
INCLUDES    := source ../backup/source

CFLAGS      := -g -Wall -O2 -ffunction-sections $(MACHDEP)
CFLAGS      += $(INCLUDE) -D__WIIU__ -D__WUT__
CXXFLAGS    := $(CFLAGS) -std=gnu++20 $(DEFS)
ASFLAGS     := -g $(ARCH)
LDFLAGS      = -g $(ARCH) $(RPXSPECS) -Wl,-Map,$(notdir $*.map)
LIBS        := -lmocha -lwut
LIBDIRS     := $(PORTLIBS) $(WUT_ROOT) $(WUT_ROOT)/usr

WUHB_OPTIONS := --name="GamePad Check" --short-name="GamePad Check" --author=hamsterb0t --icon=$(TOPDIR)/icon.png

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)
CFILES          := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES        := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
export LD       := $(CXX)
export OFILES   := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all
all: $(BUILD)
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -fr $(BUILD) $(TARGET).wuhb $(TARGET).rpx $(TARGET).elf
else
DEPENDS := $(OFILES:.o=.d)
all: $(OUTPUT).wuhb
$(OUTPUT).wuhb: $(OUTPUT).rpx
$(OUTPUT).rpx: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
-include $(DEPENDS)
endif
