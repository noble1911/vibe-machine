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
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# GRAPHICS is a list of directories containing graphics files
# GFXBUILD is the directory where converted graphics files will be placed
#   If set to $(BUILD), it will statically link in the converted
#   files as if they were data files.
#
# NO_SMDH: if set to anything, no SMDH file is generated.
# ROMFS is the directory which contains the RomFS, relative to the Makefile (Optional)
# APP_TITLE is the name of the app stored in the SMDH file (Optional)
# APP_DESCRIPTION is the description of the app stored in the SMDH file (Optional)
# APP_AUTHOR is the author of the app stored in the SMDH file (Optional)
# ICON is the filename of the icon (.png), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.png
#     - icon.png
#     - <libctru folder>/default_icon.png
#---------------------------------------------------------------------------------
TARGET		:=	vibe-machine
BUILD		:=	build
SOURCES		:=	source
DATA		:=	data
INCLUDES	:=	include
GRAPHICS	:=	gfx
GFXBUILD	:=	$(BUILD)
ROMFS		:=	romfs
#GFXBUILD	:=	$(ROMFS)/gfx

APP_TITLE	:=	Vibe Machine$(if $(VM_VERSION), $(VM_VERSION))
APP_DESCRIPTION	:=	Pocket synth & tape groovebox
APP_AUTHOR	:=	noble1911
ICON		:=	cia/icon.png
# CIA (make cia, tools/make-cia.sh): the tools to build it (makerom,
# bannertool: see .github/workflows/build.yml for where they come from).
MAKEROM		?=	makerom
BANNERTOOL	?=	bannertool

#---------------------------------------------------------------------------------
# AMY synthesizer (MIT) -- git submodule, pinned. Only the portable core is
# compiled: no miniaudio, i2s, or desktop MIDI layers. source/amy_platform_3ds.c
# supplies the platform hooks those layers would normally provide.
#---------------------------------------------------------------------------------
# The build compiles a copy of AMY's source with its two-core rendering
# switched on (tools/amy-dualcore.sh); the submodule itself is untouched.
AMY_SRC		:=	third_party/amy/src
AMY_DIR		:=	build/amy-src
AMY_CFILES	:=	amy.c algorithms.c api.c amy_midi.c custom.c cv_trigger.c \
			delay.c envelope.c examples.c filters.c instrument.c \
			interp_partials.c log2_exp2.c midi_mappings.c note_output.c \
			oscillators.c parse.c patches.c pcm.c sequencer.c transfer.c
# The 3DS release renders three blocks in the same playback time as
# four native-rate blocks. Use STUDIO_LIVE=0 for the old profile.
STUDIO_LIVE ?= 1
ifeq ($(STUDIO_LIVE),1)
RENDER_FLAGS := -DVM_STUDIO_LIVE -DVM_AMY_SAMPLE_RATE=24546 -DBLOCKS_PER_WAVEBUF=3
else
RENDER_FLAGS := -DVM_AMY_SAMPLE_RATE=32728
endif
AMY_DEFINES	:=	-DAMY_NO_MINIAUDIO -DAMY_WAVETABLE -DBLOCK_SIZE_BITS=7 -DVM_AMY_DUALCORE $(RENDER_FLAGS) \
		-DGAMMA9001  # all of AMY's drum kits (their samples: romfs/drums.bin, tools/make-drums.sh)

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -Wall -O2 -mword-relocations \
			-ffunction-sections \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -D__3DS__ -DVM_SHARE $(AMY_DEFINES)
# HOME's ABOUT shows it: a release's tag, or nothing (a dev build).
ifdef VM_VERSION
CFLAGS	+=	-DVM_VERSION='"$(VM_VERSION)"'
endif
ifdef DEMO
# Screenshot/attract build: cycles themes and plays silent notes by itself.
CFLAGS	+=	-DVM_DEMO
endif
ifdef STORY
# Story build: plays a scripted session that makes a song from nothing,
# through the real touch handlers, with captions (for the demo video).
# Keeps its files in its own folder on the SD card.
CFLAGS	+=	-DVM_STORY
endif
ifdef TOUR
# With STORY=1: the feature tour (every feature, one by one) instead of the
# zero-to-song story.
CFLAGS	+=	-DVM_TOUR
endif
ifdef RECORD
# With STORY=1: the story records itself (screens every 4th frame, and the
# sound) to sdmc:/3ds/vibe-machine-story/record/ for tools/make-video.sh.
CFLAGS	+=	-DVM_RECORD
endif

ifdef TUNE
# A tuning build: the perf log (sdmc:/3ds/vibe-machine/perf.txt), the mixer's
# own timer, and L+R+SELECT stepping core 1's allowance.
CFLAGS	+=	-DVM_TUNE
endif
# Extra flags for a test build, e.g. make EXTRA="-DVM_SLOW_WORKER" (engine.c).
CFLAGS	+=	$(EXTRA)

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS	:= -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(CTRULIB) $(PORTLIBS)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(CURDIR)/$(AMY_DIR) \
			$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c))) $(AMY_CFILES)
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
ifeq ($(GFXBUILD),$(BUILD))
#---------------------------------------------------------------------------------
export T3XFILES :=  $(GFXFILES:.t3s=.t3x)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
export ROMFS_T3XFILES	:=	$(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES		:=	$(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_SOURCES 	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) \
			$(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
			$(addsuffix .o,$(T3XFILES))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES	:=	$(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
			$(addsuffix .h,$(subst .,_,$(BINFILES))) \
			$(GFXFILES:.t3s=.h)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(AMY_DIR) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh)

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.png)
	ifneq (,$(findstring $(TARGET).png,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).png
	else
		ifneq (,$(findstring icon.png,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.png
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif

.PHONY: all clean cia

#---------------------------------------------------------------------------------
all: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES)
	@sh tools/amy-dualcore.sh $(AMY_SRC) $(AMY_DIR)
	@sh tools/make-drums.sh third_party/amy $(ROMFS)/drums.bin
	@python3 tools/make-releases.py $(BUILD)/vm_releases.inc
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

#---------------------------------------------------------------------------------
# The CIA installer: the same app as the .3dsx, as a HOME Menu title, with
# its banner (box art) and a little jingle.
cia: all
	@MAKEROM="$(MAKEROM)" BANNERTOOL="$(BANNERTOOL)" sh tools/make-cia.sh $(TARGET).elf $(TARGET).smdh $(ROMFS) $(TARGET).cia

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(TARGET).cia $(OUTPUT).smdh $(TARGET).elf $(GFXBUILD)

#---------------------------------------------------------------------------------
$(GFXBUILD)/%.t3x	$(BUILD)/%.h	:	%.t3s
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS) $(TOPDIR)/$(ROMFS)/radio.txt $(TOPDIR)/$(ROMFS)/share-ca.pem

$(OFILES_SOURCES) : $(HFILES)

# AMY is the audio hot path: build it at -O3 and keep its upstream warning set
# quiet (it is vendored code; warnings there are not ours to fix here).
$(AMY_CFILES:.c=.o) : CFLAGS += -O3 -w
# The audio thread's own per-sample loops (mixer hook, PUNCH, FX, tape) too.
mixer.o punch.o fx.o tape.o audio_out.o crewplay.o crewmorph.o : CFLAGS += -O3

$(OUTPUT).elf	:	$(OFILES)

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
.PRECIOUS	:	%.t3x %.shbin
#---------------------------------------------------------------------------------
%.t3x.o	%_t3x.h :	%.t3x
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------
%.shbin.o %_shbin.h : %.shbin
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
