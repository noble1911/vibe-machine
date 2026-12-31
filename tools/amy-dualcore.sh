#!/bin/sh
# amy-dualcore.sh SRC DST -- a copy of AMY's source set up for the 3DS:
# its two-core rendering switched on for us (VM_AMY_DUALCORE), as AMY does
# for the ESP32 and RP2040, and its sample rate settable (VM_AMY_SAMPLE_RATE:
# the 3DS's DSP plays 32728 Hz, so rendering more than that is wasted). The submodule itself stays untouched at its pinned
# commit; the build compiles this copy. Files are only rewritten when they
# change, so a rebuild doesn't recompile AMY for nothing.
set -e
SRC="$1"
DST="$2"
mkdir -p "$DST"
for f in "$SRC"/*.c "$SRC"/*.h; do
    b=$(basename "$f")
    if [ "$b" = "amy.h" ]; then
        sed -e 's/^#if (defined (ESP_PLATFORM) ||/#if (defined (VM_AMY_DUALCORE) || defined (ESP_PLATFORM) ||/' \
            -e 's/^#define AMY_SAMPLE_RATE 44100 *$/#ifdef VM_AMY_SAMPLE_RATE\
#define AMY_SAMPLE_RATE VM_AMY_SAMPLE_RATE\
#else\
#define AMY_SAMPLE_RATE 44100\
#endif\
#ifndef __ANDROID__\
#define VM_3DS_RENDER 1\
#endif\
extern int vm_amy_pipeline;\
extern int vm_amy_mix_from;\
void vm_amy_merge_cores(void);\
void vm_amy_advance_time(void);/' "$f" > "$DST/.amy.h.new"
        grep -q 'defined (VM_AMY_DUALCORE)' "$DST/.amy.h.new" && grep -q 'VM_AMY_SAMPLE_RATE' "$DST/.amy.h.new" ||
            { echo "amy-dualcore.sh: amy.h changed upstream, update the patterns" >&2; exit 1; }
        if cmp -s "$DST/.amy.h.new" "$DST/amy.h"; then rm "$DST/.amy.h.new"; else mv "$DST/.amy.h.new" "$DST/amy.h"; fi
    elif [ "$b" = "oscillators.c" ]; then
        # render_lut_cub_sized is private to render_lpf_lut, which
        # selects its LUTs from saw_fxpt_lutset for both saw and pulse.
        cache="$(dirname "$0")/amy-saw.h"
        if ! cmp -s "$cache" "$DST/amy-saw.h"; then cp "$cache" "$DST/amy-saw.h"; fi
        sed -e '/^static AMY_NOINLINE AMY_IRAM_ATTR PHASOR render_lut_cub_sized(/i\
#include "amy-saw.h"' \
            -e '/^static AMY_NOINLINE AMY_IRAM_ATTR PHASOR render_lut_cub_sized(/,/^}/ {
            /^    if (lut == NULL) return phase;/a\
#ifdef VM_3DS_RENDER\
    const VmSaw *cached = vm_saw_lookup(lut);\
    if (cached) return vm_saw_render(buf, phase, step, incoming_amp, ending_amp, cached, lut->log_2_table_size, pmax_value);\
#endif
            }' "$f" > "$DST/.oscillators.c.new"
        grep -q 'if (cached) return vm_saw_render' "$DST/.oscillators.c.new" ||
            { echo "amy-dualcore.sh: check the saw renderer against upstream AMY" >&2; exit 1; }
        fm="$(dirname "$0")/amy-fm.h"
        if ! cmp -s "$fm" "$DST/amy-fm.h"; then cp "$fm" "$DST/amy-fm.h"; fi
        printf '\n#include "amy-fm.h"\n' >> "$DST/.oscillators.c.new"
        if cmp -s "$DST/.oscillators.c.new" "$DST/$b"; then rm "$DST/.oscillators.c.new"; else mv "$DST/.oscillators.c.new" "$DST/$b"; fi
    elif [ "$b" = "algorithms.c" ]; then
        # Without feedback a sine operator can overwrite its input in place.
        # Leave feedback, missing operators and any other waves to AMY.
        sed '/^        if (!(algo.ops\[op\] \& OUT_BUS_ADD)) {/i\
#if defined(VM_3DS_RENDER) \&\& defined(AMY_USE_FIXEDPOINT)\
        const uint16_t src = synth[osc]->algo_source[op];\
        if (feedback_level <= 0 \&\& AMY_IS_SET(synth[osc]->algo_source[op]) \&\& synth[src] \&\&\
            synth[src]->role == SYNTH_IS_ALGO_SOURCE \&\& synth[src]->wave == SINE \&\& in_buf != out_buf) {\
            extern SAMPLE vm_fm_render(SAMPLE *, const SAMPLE *, uint16_t, uint16_t, SAMPLE, int, int);\
            hold_and_modify(src);\
            SAMPLE *dst = out_buf == SCRATCH ? BUS_ONE : out_buf;\
            SAMPLE peak = vm_fm_render(dst, in_buf, src, osc, mod_amp, algo.ops[op] \& OUT_BUS_ADD, dst == buf);\
            if (peak > max_value) max_value = peak;\
            continue;\
        }\
#endif' "$f" > "$DST/.algorithms.c.new"
        grep -q 'peak = vm_fm_render' "$DST/.algorithms.c.new" ||
            { echo "amy-dualcore.sh: check FM routing against upstream AMY" >&2; exit 1; }
        if cmp -s "$DST/.algorithms.c.new" "$DST/$b"; then rm "$DST/.algorithms.c.new"; else mv "$DST/.algorithms.c.new" "$DST/$b"; fi
    elif [ "$b" = "amy.c" ]; then
        # The pipeline (engine.c): core 1 renders the NEXT block's
        # oscillators while core 0 mixes this one down. For that, the
        # mixdown must not read core 1's buffers (the engine merges them
        # itself, before core 1 starts again), nor move AMY's clock under
        # the renderer (the engine advances it at a fixed point). Both stay
        # as they were unless vm_amy_pipeline is set.
        # In play_delta each item changes just one parameter. Pitch and
        # velocity dominate chord bursts. Skip the unrelated patch and FX
        # checks between their handlers, keeping both handlers unchanged.
        # A chained oscillator can already have rendered into its parent's
        # buffer. render_osc_wave would leave a fresh scratch buffer empty.
        # Keep the call when a render hook might replace that empty block.
        # For a fixed centre pan the two gains are identical, with no
        # ramp. Keep AMY's gain conversion and fixed-point rounding.
        # Only a fresh attack or PARTIAL uses the amplitude at the
        # start of this block. Sustained voices already have it. Keep
        # advancing both envelopes, including the lookahead calculation.
        # The pipeline merges just the worker buses it wrote. Clear each
        # of those on first use instead of clearing every bus twice.
        # A sine operator inside a DX7 algorithm feeds render_fm_sine,
        # which uses pitch and amplitude. Filtering, drive and panning
        # apply to the parent voice after the operators are combined.
        sed -e '/^    algo_init();/a\
#if defined(AMY_USE_FIXEDPOINT) \&\& defined(VM_3DS_RENDER)\
    extern void vm_saw_init(void);\
    extern void vm_fm_init(void);\
    vm_fm_init();\
    vm_saw_init();\
#endif' \
            -e '/^    float filter_logfreq = combine_controls(ctrl_inputs, synth\[osc\]->filter_logfreq_coefs);/i\
#ifdef VM_3DS_RENDER\
    if (synth[osc]->role != SYNTH_IS_ALGO_SOURCE || synth[osc]->wave != SINE) {\
#endif' \
            -e '/^    float new_amp = amp_combine_controls(ctrl_inputs, synth\[osc\]->amp_coefs);/i\
#ifdef VM_3DS_RENDER\
    } // VM: output controls\
    float new_amp = (synth[osc]->wave == PARTIAL || msynth[osc]->last_amp == 0) ? amp_combine_controls(ctrl_inputs, synth[osc]->amp_coefs) : 0;\
#else' \
            -e '/^    float new_amp = amp_combine_controls(ctrl_inputs, synth\[osc\]->amp_coefs);/a\
#endif' \
            -e '/^            uint16_t bus = synth\[osc\]->bus;/i\
            if (synth[osc]->render_clock == amy_global.total_samples \&\& !amy_global.config.amy_external_render_hook) continue;' \
            -e '/^        float lgain_start = lgain_of_pan(pan_start) \* level;/i\
        if (pan_start == 0.5f \&\& pan_end == 0.5f) {\
            const SAMPLE gain = F2S(lgain_of_pan(0.5f) * level);\
            for (uint16_t i = 0; i < AMY_BLOCK_SIZE; ++i) {\
                const SAMPLE scaled = MUL8_SS(gain, mono_src[i]);\
                stereo_dest[i] += scaled;\
                stereo_dest[AMY_BLOCK_SIZE + i] += scaled;\
            }\
            AMY_PROFILE_STOP(MIX_WITH_PAN)\
            return;\
        }' \
            -e '/^    if(d->param == WAVE) {/i\
    else if (d->param != VELOCITY) {  // VM: other parameters' \
            -e '/^    if(d->param == VELOCITY) {/i\
    }  // VM: end other parameters' \
            -e 's/^        for (int16_t i=0; i < AMY_BLOCK_SIZE \* AMY_NCHANS; ++i)  fbl\[0\]\[bus\]\[i\] += fbl\[1\]\[bus\]\[i\];$/        for (int16_t i=0; !vm_amy_pipeline \&\& i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)  fbl[0][bus][i] += fbl[1][bus][i];/' \
            -e '/^AMY_IRAM_ATTR void amy_render(/i\
static uint32_t vm_worker_buses;' \
            -e '/^    AMY_PROFILE_START(AMY_RENDER)/a\
    uint32_t vm_written = 0;\
#ifdef VM_3DS_RENDER\
    const int vm_lazy_clear = core == 1 \&\& vm_amy_pipeline \&\& amy_global.highest_bus < 32;\
#else\
    const int vm_lazy_clear = 0;\
#endif\
    if (!vm_lazy_clear)' \
            -e '/^            uint16_t bus = synth\[osc\]->bus;/a\
            if (vm_lazy_clear \&\& !(vm_written \& (1u << bus)))\
                bzero(fbl[core][bus], sizeof(SAMPLE) * AMY_BLOCK_SIZE * AMY_NCHANS);\
            if (bus < 32) vm_written |= 1u << bus;' \
            -e '/^    core_max\[core\] = max_max;/a\
    if (core == 1) vm_worker_buses = vm_written;' \
            -e 's/^    amy_global.total_blocks++;$/    if (!vm_amy_pipeline) amy_global.total_blocks++;/' \
            -e 's/^            for (int bus = 0; bus <= amy_global.highest_bus; ++bus) {$/            for (int bus = vm_amy_mix_from; bus <= amy_global.highest_bus; ++bus) {/' "$f" > "$DST/.amy.c.new"
        cat >> "$DST/.amy.c.new" <<'PIPE'

// --- Vibe Machine's pipeline hooks (tools/amy-dualcore.sh) ---
int vm_amy_pipeline = 0;
// The first bus the final mixdown adds up. The mixer's hook empties the
// strips' buses into the master, so the engine starts it at the master.
int vm_amy_mix_from = 0;
void vm_amy_merge_cores(void) {
    // Only the worker writes this mask, before signalling job completion.
    // AMY clears every bus before rendering, so untouched buses add zero.
    for (int bus = 0; bus <= amy_global.highest_bus; ++bus) {
        if (bus < 32 && !(vm_worker_buses & (1u << bus))) continue;
        for (int i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i) fbl[0][bus][i] += fbl[1][bus][i];
    }
}
void vm_amy_advance_time(void) {
    amy_global.total_blocks++;
    amy_global.total_samples = amy_global.total_blocks * AMY_BLOCK_SIZE;
    amy_global.time = amy_global.total_samples * (1.0f / AMY_SAMPLE_RATE);
}
PIPE
        awk '/^    if\(d->param == MIDI_NOTE\) {/ { pitch=NR }
             /VM: other parameters/ { start=NR }
             /VM: end other parameters/ { stop=NR }
             END { exit !(pitch && start > pitch && stop > start) }' "$DST/.amy.c.new" &&
            grep -Fq 'vm_saw_init();' "$DST/.amy.c.new" &&
            grep -Fq 'role != SYNTH_IS_ALGO_SOURCE || synth[osc]->wave != SINE' "$DST/.amy.c.new" &&
            grep -Fq 'last_amp == 0) ? amp_combine_controls' "$DST/.amy.c.new" &&
            grep -Fq 'if (vm_lazy_clear && !(vm_written & (1u << bus)))' "$DST/.amy.c.new" &&
            grep -q 'render_clock == amy_global.total_samples && !amy_global.config.amy_external_render_hook' "$DST/.amy.c.new" &&
            grep -q 'const SAMPLE scaled = MUL8_SS(gain, mono_src\[i\]);' "$DST/.amy.c.new" &&
            grep -q '!vm_amy_pipeline \&\& i < AMY_BLOCK_SIZE' "$DST/.amy.c.new" && grep -q 'if (!vm_amy_pipeline) amy_global.total_blocks++;' "$DST/.amy.c.new" &&
            grep -q 'vm_written |= 1u << bus' "$DST/.amy.c.new" && grep -q 'vm_worker_buses = vm_written' "$DST/.amy.c.new" &&
            grep -q 'for (int bus = vm_amy_mix_from; bus <= amy_global.highest_bus' "$DST/.amy.c.new" ||
            { echo "amy-dualcore.sh: amy.c changed upstream, update the patterns" >&2; exit 1; }
        if cmp -s "$DST/.amy.c.new" "$DST/amy.c"; then rm "$DST/.amy.c.new"; else mv "$DST/.amy.c.new" "$DST/amy.c"; fi
    elif ! cmp -s "$f" "$DST/$b"; then
        cp -p "$f" "$DST/$b"
    fi
done
