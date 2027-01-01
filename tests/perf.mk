# Use the app's production rate and two-core AMY copy. Keep these objects
# separate from both the ordinary probes and the normal 3DS app.
PERF_DIR := build/perf7
PERF_AMY := $(PERF_DIR)/amy
PERF_APP := engine amy_split mixer shots sounds tables synthedit sampler music drums crew crewstock crewplay crewmorph fx tape audio_out punch seq mixes click
PERF_FLAGS := $(subst -I$(AMY),-I$(PERF_AMY),$(CFLAGS)) -DVM_AMY_DUALCORE -DVM_AMY_SAMPLE_RATE=32728 -DVM_PERF -DVM_PERF2 -I.
PERF_HOST := $(PERF_FLAGS) -I$(SHIM)/include -D_GNU_SOURCE -DPROBE_NO_DELAY_MS
PERF_ARM := $(PERF_FLAGS) -I$(DEVKITPRO)/libctru/include -D__3DS__ -DVM_TUNE -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -ffunction-sections
PERF_CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
PERF_OBJS := perf_probe.o perf_reverb.o $(addsuffix .o,$(PERF_APP)) $(notdir $(AMY_OBJ))
PERF_HOST_OBJS := $(addprefix $(PERF_DIR)/host/,$(PERF_OBJS) sys.o storage.o drawwave.o probe_platform.o perf_sink.o)
PERF_ARM_OBJS := $(addprefix $(PERF_DIR)/arm/,$(PERF_OBJS) amy_platform_3ds.o perf_ui.o \
    ui.o ui_top.o ui_bottom.o ui_home.o ui_studio.o studio.o crewface.o theme.o shapes.o motif.o core.o grooves.o riffs.o storage.o dice.o \
    songs.o samples.o presets.o wav.o drawwave.o mic.o)
.PHONY: perf perf-3ds
perf: $(PERF_DIR)/host-probe
	./$< $(PERF_DIR)/host.csv
perf-3ds: $(PERF_DIR)/vibe-perf.3dsx

$(PERF_AMY)/.ready: $(wildcard $(AMY)/*.c $(AMY)/*.h) ../tools/amy-dualcore.sh ../tools/amy-saw.h ../tools/amy-fm.h
	sh ../tools/amy-dualcore.sh $(AMY) $(PERF_AMY)
	touch $@

vpath %.c ../source $(SHIM)
$(PERF_DIR)/host/%.o: %.c perf.mk
	@mkdir -p $(@D)
	$(CC) $(PERF_HOST) $(PERF_EXTRA) -MMD -MP -Wall -c $< -o $@
$(PERF_DIR)/arm/%.o: %.c perf.mk
	@mkdir -p $(@D)
	$(PERF_CC) $(PERF_ARM) $(PERF_EXTRA) -MMD -MP -Wall -c $< -o $@
$(PERF_HOST_OBJS) $(PERF_ARM_OBJS): $(PERF_AMY)/.ready
$(PERF_DIR)/arm/core.o: build/vm_releases.inc
$(PERF_DIR)/arm/core.o: PERF_EXTRA += -Ibuild
# Sample the counters on the audio thread, exactly between blocks.
$(filter %/audio_out.o,$(PERF_HOST_OBJS) $(PERF_ARM_OBJS)): PERF_EXTRA += -Dengine_block_done=perf_block_done
# Redirect the call in amy.c only. delay.c keeps the original implementation.
$(filter %/amy.o,$(PERF_HOST_OBJS) $(PERF_ARM_OBJS)): private PERF_EXTRA += -Dstereo_reverb=perf_stereo_reverb
$(filter %/mixer.o %/punch.o %/fx.o %/tape.o %/audio_out.o %/crewplay.o %/crewmorph.o,$(PERF_HOST_OBJS) $(PERF_ARM_OBJS)): PERF_EXTRA += -O3
$(addprefix $(PERF_DIR)/host/,$(notdir $(AMY_OBJ))): $(PERF_DIR)/host/%.o: $(AMY)/%.c perf.mk
	@mkdir -p $(@D)
	$(CC) $(PERF_HOST) $(PERF_EXTRA) -O3 -w -c $(PERF_AMY)/$*.c -o $@
$(addprefix $(PERF_DIR)/arm/,$(notdir $(AMY_OBJ))): $(PERF_DIR)/arm/%.o: $(AMY)/%.c perf.mk
	@mkdir -p $(@D)
	$(PERF_CC) $(PERF_ARM) $(PERF_EXTRA) -O3 -w -c $(PERF_AMY)/$*.c -o $@

$(PERF_DIR)/host-probe: $(PERF_HOST_OBJS)
	$(CC) $^ $(LIBS) -o $@
$(PERF_DIR)/vibe-perf.elf: $(PERF_ARM_OBJS)
	$(PERF_CC) $(PERF_ARM) -specs=3dsx.specs -Wl,--gc-sections $^ -L$(DEVKITPRO)/libctru/lib -lcitro2d -lcitro3d -lctru -lm -o $@
$(PERF_DIR)/vibe-perf.3dsx: $(PERF_DIR)/vibe-perf.elf ../cia/icon.png
	$(DEVKITPRO)/tools/bin/smdhtool --create "Vibe Perf V7" "Audio and graphics benchmark" "Vibe Machine" ../cia/icon.png $(PERF_DIR)/vibe-perf.smdh
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=$(PERF_DIR)/vibe-perf.smdh

-include $(PERF_HOST_OBJS:.o=.d) $(PERF_ARM_OBJS:.o=.d)
