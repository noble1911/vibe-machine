// Included in AMY's fixed-point oscillators.c by amy-dualcore.sh.
// A JUNO pulse reads two saws per sample. The four neighbouring table
// values and their cubic differences are fixed for the life of the app.
// Keep AMY's exact interpolation and rounding, even on a falling ramp.
#ifdef VM_3DS_RENDER
typedef struct {
    int32_t base, slope, cubic, quadratic;
} VmSaw;

// Two tables per octave, 64 through 512 samples. Bound RAM to 30 KiB.
// Other sizes still use AMY's original kernel.
static VmSaw vm_saw_cells[2 * (64 + 128 + 256 + 512)];
static const VmSaw *vm_saw_cache[sizeof(saw_fxpt_lutset) / sizeof(*saw_fxpt_lutset)];

static const VmSaw *vm_saw_lookup(const LUT *lut) {
    // Fall back to the original kernel for any other waveform.
    uintptr_t offset = (uintptr_t)lut - (uintptr_t)saw_fxpt_lutset;
    return offset < sizeof(saw_fxpt_lutset) ? vm_saw_cache[offset / sizeof(*lut)] : NULL;
}

void vm_saw_init(void) {
    unsigned used = 0;
    for (unsigned i = 0; i < sizeof(vm_saw_cache) / sizeof(*vm_saw_cache); ++i) {
        const LUT *lut = &saw_fxpt_lutset[i];
        const unsigned n = lut->table_size;
        if (n < 64 || n > 512 || used + n > sizeof(vm_saw_cells) / sizeof(*vm_saw_cells)) continue;
        vm_saw_cache[i] = vm_saw_cells + used;
        for (unsigned j = 0; j < n; ++j) {
            const int a = lut->table[(j + n - 1) % n], b = lut->table[j];
            const int c = lut->table[(j + 1) % n], d = lut->table[(j + 2) % n];
            vm_saw_cells[used++] = (VmSaw){b * 256, c - b, d - a - 3 * (c - b), d + 2 * (a - b) - b};
        }
    }
}

static AMY_NOINLINE PHASOR vm_saw_render(SAMPLE *buf, PHASOR phase, PHASOR step,
                                         SAMPLE from, SAMPLE to, const VmSaw *cells,
                                         int bits, SAMPLE *peak) {
    const SAMPLE delta = SHIFTR(to - from, BLOCK_SIZE_BITS);
    SAMPLE high = 0;
    // Shift the wrapping phase up one bit so unsigned addition wraps
    // at one cycle. The top bits now give the table index directly.
    uint32_t pos = (uint32_t)phase << 1, inc = (uint32_t)step << 1;
    for (unsigned i = 0; i < AMY_BLOCK_SIZE; ++i, pos += inc, from += delta) {
        const VmSaw *cell = cells + (pos >> (32 - bits));
        const SAMPLE frac = (pos << bits) >> 9, f = frac >> 7;
        const SAMPLE sixth = SHIFTR(MUL0_SS(F2S(1.0f) - frac, F2S(0.16666666666667f)), 7);
        // Keep the low 32 bits before each arithmetic shift, including
        // around the saw discontinuity where a signed product can overflow.
        const SAMPLE t = (int32_t)((uint32_t)cell->cubic * f) >> 16;
        const SAMPLE next = (int32_t)((uint32_t)(t + cell->quadratic) * sixth) >> 8;
        const SAMPLE sample = cell->base + ((int32_t)((uint32_t)(cell->slope + ((-next) >> 8)) * f) >> 8);
        SAMPLE value = buf[i] + MULA_SS(sample, from);
        buf[i] = value;
        if (value < 0) value = -value;
        if (value > high) high = value;
    }
    *peak = high;
    return pos >> 1;
}
#endif
