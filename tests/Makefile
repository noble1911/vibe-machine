# Host-side checks: build AMY natively and exercise Vibe Machine's sounds
# and effects without a 3DS.   make -C tests
AMY := ../third_party/amy/src
AMY_SRC := $(addprefix $(AMY)/,amy.c algorithms.c api.c amy_midi.c custom.c cv_trigger.c \
	delay.c envelope.c examples.c filters.c instrument.c interp_partials.c log2_exp2.c \
	midi_mappings.c note_output.c oscillators.c parse.c patches.c pcm.c sequencer.c transfer.c)
AMY_OBJ := $(patsubst $(AMY)/%.c,build/amy-g/%.o,$(AMY_SRC))
CFLAGS := -O2 -DAMY_NO_MINIAUDIO -DAMY_WAVETABLE -DBLOCK_SIZE_BITS=7 -DGAMMA9001 -I$(AMY) -I../source
LIBS := -lm -lpthread

.PHONY: all clean bank
all: bank build/dual_probe build/sound_probe build/fx_probe build/logic_probe build/tape_probe build/seq_probe build/songs_probe build/mix_probe build/mixes_probe build/core_probe build/shots_probe build/crew_probe build/crew_handheld build/crew_live build/queue_probe build/controls_probe
	./build/controls_probe
	./build/queue_probe
	./build/sound_probe
	./build/fx_probe
	./build/logic_probe
	./build/tape_probe
	./build/seq_probe
	./build/shots_probe
	./build/crew_probe
	./build/crew_handheld
	./build/crew_live
	./build/mixes_probe
	./build/songs_probe
	./build/mix_probe
	./build/core_probe
	./build/dual_probe

build/controls_probe: controls_probe.c ../source/controls.c ../source/controls.h ../android/shim/include/3ds.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(SHIM)/include -Wall -Wextra $(filter %.c,$^) -o $@

build/queue_probe: queue_probe.c ../source/audio_queue.h ../android/shim/include/3ds.h
	@mkdir -p build
	$(CC) $(CFLAGS) -I$(SHIM)/include -Wall -Wextra $< -o $@

build/amy-g/%.o: $(AMY)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c $< -o $@

bank: build/bank_probe build/bank_dual_probe
	./build/bank_probe reference build/bank-ref.raw
	./build/bank_dual_probe fast build/bank-fast.raw
	cmp build/bank-ref.raw build/bank-fast.raw

build/bank_probe: bank_probe.c probe_platform.c ../source/amy_bank_note.h ../source/sampler.h $(AMY_OBJ)
	$(CC) $(CFLAGS) -Wall -Wextra $(filter %.c %.o,$^) $(LIBS) -o $@

build/sound_probe: sound_probe.c probe_platform.c ../source/sounds.c ../source/synthedit.c ../source/sampler.c ../source/music.c ../source/drums.c ../source/tables.c $(AMY_OBJ) ../source/drawwave.c | build/drums.bin
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/fx_probe: fx_probe.c ../source/fx.c ../source/punch.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/logic_probe: logic_probe.c ../source/grooves.c ../source/dice.c ../source/storage.c ../source/crew.c ../source/shots.c ../source/music.c ../source/sampler.c ../source/wav.c ../source/synthedit.c ../source/drawwave.c ../source/presets.c ../source/drums.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/tape_probe: tape_probe.c ../source/tape.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/seq_probe: seq_probe.c ../source/seq.c ../source/music.c ../source/click.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/shots_probe: shots_probe.c ../source/shots.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

CREW_TEST_SRC := ../source/crew.c ../source/crewstock.c ../source/crewplay.c ../source/crewmorph.c ../source/storage.c ../source/shots.c ../source/sampler.c ../source/music.c ../source/synthedit.c ../source/drums.c
build/crew_probe: crew_probe.c $(CREW_TEST_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/crew_load: crew_load.c $(CREW_TEST_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/crew_live build/crew_live_load: CFLAGS += -DVM_STUDIO_LIVE -DRATE=24546
build/crew_live: CFLAGS += -DVM_GAP_LOG
build/crew_handheld build/crew_live: crew_probe.c $(CREW_TEST_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -O3 -DVM_CREW_HANDHELD -Wall -Wextra $^ $(LIBS) -o $@

build/crew_handheld_load build/crew_live_load: crew_load.c $(CREW_TEST_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -O3 -DVM_CREW_HANDHELD -Wall -Wextra $^ $(LIBS) -o $@

build/mixes_probe: mixes_probe.c ../source/mixes.c ../source/wav.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/songs_probe: songs_probe.c ../source/samples.c ../source/sampler.c ../source/songs.c ../source/storage.c ../source/crew.c ../source/shots.c ../source/dice.c ../source/music.c ../source/synthedit.c ../source/drums.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

# Compare separately rounded channel products bit for bit. A fused multiply-add
# in the reference can round differently from the loop that stores each channel.
build/mix_probe: private CFLAGS += -DVM_TEST_DRIVE -ffp-contract=off
build/mix_probe: mix_probe.c probe_platform.c ../source/mixer.c ../source/shots.c ../source/sounds.c ../source/tables.c ../source/synthedit.c ../source/sampler.c ../source/music.c $(AMY_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/inspect_song: inspect_song.c ../source/storage.c ../source/crew.c ../source/shots.c ../source/sampler.c ../source/music.c ../source/synthedit.c ../source/drums.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

build/bench_probe: bench_probe.c probe_platform.c ../source/mixer.c ../source/shots.c ../source/sounds.c ../source/tables.c ../source/synthedit.c ../source/sampler.c ../source/music.c $(AMY_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

# AMY's drum banks (the app has them in its romfs), for the kit checks.
build/drums.bin: ../tools/make-drums.sh
	sh ../tools/make-drums.sh ../third_party/amy $@

# The 3DS build's two-core AMY (tools/amy-dualcore.sh), for dual_probe.
AMY_DUAL := build/amy-dual-src
AMY_DUAL_OBJ := $(patsubst $(AMY)/%.c,build/amy-dual-g/%.o,$(AMY_SRC))
$(AMY_DUAL)/.ready: $(wildcard $(AMY)/*.c $(AMY)/*.h) ../tools/amy-dualcore.sh ../tools/amy-saw.h ../tools/amy-fm.h
	sh ../tools/amy-dualcore.sh $(AMY) $(AMY_DUAL)
	touch $@
build/amy-dual-g/%.o: $(AMY_DUAL)/.ready
	@mkdir -p $(dir $@)
	$(CC) $(subst -I$(AMY),-I$(AMY_DUAL),$(CFLAGS)) -DVM_AMY_DUALCORE -w -c $(AMY_DUAL)/$*.c -o $@

build/bank_dual_probe: bank_probe.c probe_platform.c ../source/amy_bank_note.h ../source/sampler.h $(AMY_DUAL_OBJ)
	$(CC) $(subst -I$(AMY),-I$(AMY_DUAL),$(CFLAGS)) -DVM_AMY_DUALCORE -Wall -Wextra $(filter %.c %.o,$^) $(LIBS) -o $@

build/dual_probe: dual_probe.c probe_platform.c ../source/amy_split.c ../source/mixer.c ../source/shots.c ../source/sounds.c ../source/tables.c ../source/synthedit.c ../source/sampler.c ../source/music.c $(AMY_DUAL_OBJ)
	@mkdir -p build
	$(CC) $(subst -I$(AMY),-I$(AMY_DUAL),$(CFLAGS)) -DVM_AMY_DUALCORE -Wall -Wextra $^ $(LIBS) -o $@

# core.c, the app's state and actions, with everything it stands on but the
# screens, the audio output and the mic. Its <3ds.h> is the Android shim's.
CORE_SRC := core engine crew crewstock crewplay crewmorph studio amy_split mixer shots sounds tables synthedit sampler music drums drawwave seq fx punch tape dice grooves \
	riffs storage songs samples presets wav mixes click
SHIM := ../android/shim
build/vm_releases.inc: ../tools/make-releases.py ../docs/_data/releases.json
	@mkdir -p build
	python3 $< $@
build/core_probe: core_probe.c probe_platform.c $(SHIM)/sys.c $(addprefix ../source/,$(addsuffix .c,$(CORE_SRC))) $(AMY_DUAL_OBJ) build/vm_releases.inc
	@mkdir -p build
	$(CC) $(subst -I$(AMY),-I$(AMY_DUAL),$(CFLAGS)) -D_GNU_SOURCE -DVM_AMY_DUALCORE -DPROBE_NO_DELAY_MS \
		-DSTORAGE_DIR='"build/core"' -I$(SHIM)/include -Ibuild -Wall $(filter-out %.inc,$^) $(LIBS) -o $@

clean:
	rm -rf build

include perf.mk

.PHONY: sharing
SHARE_SRC := ../source/share_pack.c ../source/storage.c ../source/songs.c ../source/crew.c ../source/shots.c ../source/sampler.c ../source/music.c ../source/synthedit.c ../source/drums.c
sharing: build/share_probe build/vm-check
	python3 -B ../sharing/test_server.py

build/share_probe: share_probe.c ../source/share.c ../source/wav.c $(SHARE_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -DVM_SHARE -DSTORAGE_DIR='"."' -I$(SHIM)/include -Wall -Wextra $^ $(LIBS) -o $@

build/vm-check: ../sharing/check.c $(SHARE_SRC)
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -Wextra $^ $(LIBS) -o $@

.PHONY: radio
radio: build/radio_probe
	./build/radio_probe $(STATIONS)

build/radio_probe: radio_probe.c ../source/radio_stream.c ../source/radio_stream.h ../source/sampler.h ../third_party/minimp3.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -DRADIO_TEST radio_probe.c ../source/radio_stream.c -lm -o $@
