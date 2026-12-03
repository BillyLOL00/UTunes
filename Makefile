#---------------------------------------------------------------------------------
# UTunes - a SoundCloud client for the Nintendo Wii U (Aroma / WUHB)
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitPro")
endif

TOPDIR ?= $(CURDIR)

#---------------------------------------------------------------------------------
# WUHB metadata
#---------------------------------------------------------------------------------
APP_NAME      := UTunes
APP_SHORTNAME := UTunes
APP_AUTHOR    := UTunes contributors
APP_VERSION   := 1.0.0
APP_ICON      := $(TOPDIR)/meta/icon.png
APP_TV_SPLASH := $(TOPDIR)/meta/tv-splash.png
APP_DRC_SPLASH:= $(TOPDIR)/meta/drc-splash.png

include $(DEVKITPRO)/wut/share/wut_rules

#---------------------------------------------------------------------------------
# Toolchain layout.
#
# wut_rules appends "/lib" to every LIBDIRS entry by itself, so these must stay
# top level directories - never $(PORTLIBS)/lib or $(WUT_ROOT)/lib.
#
# The block is deliberately placed after the include: wut_rules assigns its own
# PORTLIBS, and this file is the authority on where our libraries live.
#---------------------------------------------------------------------------------
WUT_ROOT     ?= $(DEVKITPRO)/wut
PORTLIBS     := $(DEVKITPRO)/portlibs/wiiu
PPC_PORTLIBS := $(DEVKITPRO)/portlibs/ppc
LIBDIRS      := $(PORTLIBS) $(PPC_PORTLIBS) $(WUT_ROOT)

#---------------------------------------------------------------------------------
# TARGET   is the name of the output (.wuhb / .rpx / .elf)
# BUILD    is the directory where object files & intermediate files are placed
# SOURCES  is a list of directories containing source code
# INCLUDES is a list of directories containing header files
# DATA     is a list of directories containing data files
# CONTENT  is the folder packed into the bundle and mounted as romfs:/
#---------------------------------------------------------------------------------
TARGET   := UTunes
BUILD    := build
SOURCES  := src
INCLUDES := src
DATA     := romfs
CONTENT  := romfs

#---------------------------------------------------------------------------------
# Code generation. Everything is freestanding C++17: no exceptions, no RTTI,
# no iostreams - libstdc++ on wut is built for a bare-metal PowerPC target.
#---------------------------------------------------------------------------------
CFLAGS   := -g -O2 -Wall -Wno-unused-parameter -ffunction-sections -fdata-sections
CFLAGS   += $(MACHDEP)
CFLAGS   += $(INCLUDE)
CFLAGS   += -D__WIIU__ -D__WUT__ -D_GNU_SOURCE
CFLAGS   += -DUTUNES_VERSION='"$(APP_VERSION)"'

CXXFLAGS := $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti
ASFLAGS  := -g $(MACHDEP)
LDFLAGS   = -g $(MACHDEP) $(RPXSPECS) -Wl,-Map,$(notdir $*.map)

#---------------------------------------------------------------------------------
# Link order matters: dependants first, dependencies last. -lwut pulls in the
# coreinit / gx2 / proc_ui glue, -lwhb provides the Aroma entry point.
#---------------------------------------------------------------------------------
LIBS := -lSDL2_mixer -lmodplug -lSDL2 -lmpg123 \
        -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lbrotlidec -lbrotlicommon -lz \
        -ljansson -lwut -latomic -lm
#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add
# additional rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
                  $(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
# The romfs payload is read through romfs:/ at runtime, so it does not need to
# be embedded in the executable; skip it to keep the RPX small.
BINFILES := $(filter-out %.crt %.gsh,$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*))))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD := $(CC)
else
	export LD := $(CXX)
endif

export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES_SRC := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES     := $(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN := $(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE   := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                    $(foreach dir,$(LIBDIRS),-I$(dir)/include -I$(dir)/include/SDL2) \
                    -I$(CURDIR)/$(BUILD)
export LIBPATHS  := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

#---------------------------------------------------------------------------------
# The romfs folder becomes the bundle's content partition and is reachable as
# romfs:/ at runtime (the CA bundle lands in romfs/ca-bundle.crt).
#---------------------------------------------------------------------------------
export APP_CONTENT := $(TOPDIR)/$(CONTENT)

.PHONY: $(BUILD) clean all ca-bundle

#---------------------------------------------------------------------------------
all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@[ -d $(TOPDIR)/$(CONTENT) ] || mkdir -p $(TOPDIR)/$(CONTENT)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
# Convenience for local builds: fetch Mozilla's root store the same way CI does.
#---------------------------------------------------------------------------------
ca-bundle:
	@[ -d $(TOPDIR)/$(CONTENT) ] || mkdir -p $(TOPDIR)/$(CONTENT)
	@echo "fetching CA bundle ..."
	@curl -fsSL https://curl.se -o $(TOPDIR)/$(CONTENT)/ca-bundle.crt

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).wuhb $(TARGET).rpx $(TARGET).elf $(TARGET).lst

#---------------------------------------------------------------------------------
else
.PHONY: all

DEPENDS := $(OFILES:.o=.d)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
all: $(OUTPUT).wuhb

# content files are added as an extra prerequisite so a re-fetched CA bundle
# repacks the bundle even when the executable itself did not change.
$(OUTPUT).wuhb : $(OUTPUT).rpx $(wildcard $(TOPDIR)/$(CONTENT)/*)
$(OUTPUT).rpx  : $(OUTPUT).elf
$(OUTPUT).elf  : $(OFILES)

$(OFILES_SRC) : $(HFILES_BIN)

#---------------------------------------------------------------------------------
# binary data embedded with DATA (one rule per file extension used in romfs/)
#---------------------------------------------------------------------------------
%.crt.o %_crt.h : %.crt
	@echo $(notdir $<)
	@$(bin2o)

# the GX2 pixel/vertex shader pair shipped in romfs/ (see src/gfx.cpp)
%.gsh.o %_gsh.h : %.gsh
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
