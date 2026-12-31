// Included at the end of the generated oscillators.c. AMY's non-feedback
// DX7 operators use the same 256-point sine for every note. Keep the exact
// fixed-point interpolation, amplitude ramp, phase advance and peak.
#if defined(VM_3DS_RENDER) && defined(AMY_USE_FIXEDPOINT)
_Static_assert(P_FRAC_BITS == 31 && S_FRAC_BITS == 23 && L_FRAC_BITS == 15, "check AMY fixed-point scales");

typedef struct { uint32_t base, delta; } VmSine;
static VmSine vm_sines[256];

void vm_fm_init(void) {
    const LUTSAMPLE *wave = sine_fxpt_lutset[0].table;
    for (int i = 0; i < 256; i++) {
        vm_sines[i].base = (uint32_t)wave[i] << 16;
        vm_sines[i].delta = (uint32_t)(wave[(i + 1) & 255] - wave[i]);
    }
}

static inline SAMPLE vm_fm_sample(uint32_t phase, SAMPLE amp) {
    // The low 9 bits of the interpolated sample are discarded by MUL5A_SS.
    // Fold those shifts into one after the multiply-add, rounding down
    // even for a negative slope. Unsigned arithmetic wraps as on ARM.
    const VmSine *cell = &vm_sines[phase >> 24];
    const uint32_t frac = (phase >> 8) & 0xffff;
    const int32_t wave = (int32_t)(cell->base + cell->delta * frac) >> 17;
    return (int32_t)((uint32_t)wave * (amp >> 11)) >> 3;
}

// An internal bus may be replaced in place: only mod[i] is read to make
// out[i]. No scratch copy, pre-clear or peak scan for these modulators.
static inline SAMPLE vm_fm_block(SAMPLE *out, const SAMPLE *mod, uint32_t pos, uint32_t inc,
                                 SAMPLE amp, SAMPLE delta, int add, int meter) {
    SAMPLE peak = 0;
    for (int i = 0; i < AMY_BLOCK_SIZE; i++, pos += inc, amp += delta) {
        const uint32_t offset = mod ? (uint32_t)mod[i] << 9 : 0;
        const SAMPLE sample = vm_fm_sample(pos + offset, amp);
        SAMPLE value = add ? out[i] + sample : sample;
        out[i] = value;
        if (meter) {
            if (value < 0) value = -value;
            if (value > peak) peak = value;
        }
    }
    return peak;
}

SAMPLE vm_fm_render(SAMPLE *out, const SAMPLE *mod, uint16_t osc, uint16_t parent,
                    SAMPLE gain, int add, int meter) {
    if (AMY_IS_SET(synth[osc]->logratio))
        msynth[osc]->logfreq = msynth[parent]->logfreq + synth[osc]->logratio;
    const float freq = freq_of_logfreq(msynth[osc]->logfreq);
    _fm_sine_note_on(osc, freq);
    const uint32_t pos = (uint32_t)synth[osc]->phase << 1;
    const uint32_t inc = (uint32_t)F2P(freq / (float)AMY_SAMPLE_RATE) << 1;
    const SAMPLE from = MUL8_SS(F2S(msynth[osc]->last_amp), gain);
    const SAMPLE to = MUL8_SS(F2S(msynth[osc]->amp), gain);
    const SAMPLE delta = SHIFTR(to - from, BLOCK_SIZE_BITS);
    msynth[osc]->last_amp = msynth[osc]->amp;
    synth[osc]->phase = (pos + inc * AMY_BLOCK_SIZE) >> 1;
    if (!meter && !from && !to) {
        if (!add) memset(out, 0, AMY_BLOCK_SIZE * sizeof(*out));
        return 0;
    }
    if (meter) return vm_fm_block(out, mod, pos, inc, from, delta, add, 1);
    if (add) return vm_fm_block(out, mod, pos, inc, from, delta, 1, 0);
    return vm_fm_block(out, mod, pos, inc, from, delta, 0, 0);
}
#endif
