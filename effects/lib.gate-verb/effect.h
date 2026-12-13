/* Gate Verb: the 1980s non-linear reverb, as the AMS and Lexicon machines made it for gated drums and reverse
 * swells. Instead of a tail that dies away by itself, the sound is a dense burst whose loudness follows a shape over
 * Length and then stops dead. The guitar is diffused by three all-passes, then read from a line by 24 taps spread
 * over Length (each a little off its even place, so nothing rings at a fixed rate); each tap's gain follows the
 * shape, and every tap goes to both sides with its own sign. Two short all-passes per side thicken the result.
 *
 *   Type       the shape: Gate (full level from the start, sagging a little, then cut: the gated snare), Reverse
 *              (rising from nothing to full, then cut: a reverse reverb, played forwards), Swell (rising and
 *              falling smoothly, a long bloom with no tail)
 *   Length     how long the burst lasts, 100 .. 600 ms
 *   Diffusion  the input all-passes' gain, 0.4 .. 0.75: low is grainy and echoey, high a smooth wash
 *   Tone       a low-pass on the burst, 2 .. 12 kHz
 *   Mix        the burst's level (the dry signal always passes)
 *
 * The taps' gains are scaled so the three shapes are about as loud. Memory: the tapped line (32,768 samples) and the
 * all-passes in one ring, addressed from a pointer that steps back a sample each sample. Stereo: fed the mix of both
 * sides; the right side sums the same taps with other signs (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

namespace gate_verb {

/* One ring of N samples for many lines, addressed from a pointer that steps back a sample each sample: what was
 * written at offset o is read at offset o + d, d samples later. Each line owns a stretch of offsets, laid out at
 * compile time (the offsets and the mask become constants in the code). */
template <uint32_t N> struct Tank {
    static constexpr uint32_t MASK = N - 1;
    float *b = nullptr;
    uint32_t p = 0;
    bool init(os::Host &h) { b = h.alloc(N); return b != nullptr; }
    void clear() { for (uint32_t i = 0; i < N; i++) b[i] = 0.0f; }
    void step() { p = (p - 1) & MASK; }
    float rd(uint32_t o) const { return b[(p + o) & MASK]; }
    float rdf(uint32_t o, float d) const
    {
        uint32_t i = (uint32_t)d;
        float f = d - (float)i, a = rd(o + i);
        return a + (rd(o + i + 1) - a) * f;
    }
    void wr(uint32_t o, float v) { b[(p + o) & MASK] = v; }
    float ap(uint32_t o, uint32_t d, float x, float g)             /* a Schroeder all-pass, d samples long */
    {
        float y = rd(o + d), v = x + g * y;
        wr(o, v);
        return y - g * v;
    }
};
template <int K> struct Layout { uint32_t o[K]; };
template <int K> constexpr Layout<K> lay(const int (&len)[K], int extra)   /* stretches, one after another */
{
    Layout<K> l{};
    uint32_t t = 0;
    for (int i = 0; i < K; i++) { l.o[i] = t; t += (uint32_t)(len[i] + extra) + 2; }
    return l;
}

} // namespace gate_verb

struct GateVerb : os::Effect<GateVerb> {
    static constexpr os::Info info = os::Info{"Gate Verb", os::Kind::Reverb}.id("lib.gate-verb").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *TYPES[3] = {"Gate", "Reverse", "Swell"};
    os::Knob type{"Type", TYPES, 3, 0};
    os::Knob length{"Length", 100.0f, 600.0f, 250.0f, os::Unit::ms, os::Taper::Log};
    os::Knob diffusion{"Diffusion", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.6f};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.4f, os::Unit::Percent};

    static constexpr int TAPS = 24;
    /* each tap's place in its 1/24 of Length (jitter), and its signs left and right */
    static constexpr float AT[TAPS] = {0.62f, 0.31f, 0.74f, 0.18f, 0.55f, 0.83f, 0.27f, 0.49f, 0.69f, 0.22f, 0.58f, 0.36f,
                                       0.77f, 0.44f, 0.15f, 0.66f, 0.39f, 0.81f, 0.25f, 0.52f, 0.71f, 0.34f, 0.6f, 0.47f};
    static constexpr float SL[TAPS] = {1, -1, 1, 1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, -1, 1, -1, 1, 1, -1};
    static constexpr float SR[TAPS] = {1, 1, -1, 1, -1, -1, 1, -1, -1, 1, 1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, -1, 1, 1};
    static constexpr int LINE = 28800 + 2, DIFF[3] = {353, 547, 829}, POST[4] = {137, 211, 149, 223};
    static constexpr int SIZES[8] = {LINE, DIFF[0], DIFF[1], DIFF[2], POST[0], POST[1], POST[2], POST[3]};
    static constexpr gate_verb::Layout<8> L = gate_verb::lay(SIZES, 0);
    static_assert(L.o[7] + POST[3] + 2 <= 32768, "the ring holds every line");
    gate_verb::Tank<32768> t;
    uint32_t d[TAPS] = {};
    float gl[TAPS] = {}, gr[TAPS] = {};                                 /* each tap's gain, left and right */
    os::Smooth gd{0.6f};
    os::LowPass1 lp_l, lp_r;
    os::HighPass1 low_cut;
    int shape = -1;

    void init(os::Host &h)
    {
        t.init(h);
        low_cut.set(30.0f, fs());
    }
    void reset()
    {
        t.clear();
        lp_l.reset();
        lp_r.reset();
        low_cut.reset();
    }
    static float envelope(int type, float u)                            /* the burst's shape, u: 0 .. 1 along it */
    {
        switch (type) {
        case 1: return u * os::sqrt(u);                                 /* Reverse: rising */
        case 2: return os::sin(os::pi * u * os::sqrt(u));               /* Swell: up, then down (its peak at 0.63) */
        default: return 1.0f - 0.35f * u;                               /* Gate: full, sagging a little */
        }
    }
    void knobs_changed()
    {
        if (type.index() != shape) {
            shape = type.index();
            float e[TAPS], sum = 0.0f;
            for (int k = 0; k < TAPS; k++) { e[k] = envelope(shape, ((float)k + AT[k]) / (float)TAPS); sum += e[k] * e[k]; }
            float norm = 0.75f / os::sqrt(sum);
            for (int k = 0; k < TAPS; k++) { gl[k] = e[k] * norm * SL[k]; gr[k] = e[k] * norm * SR[k]; }
        }
        os::LowPass1 lp;
        lp.set(2000.0f * os::exp_map(tone, 1.0f, 6.0f), fs());
        lp_l.a = lp_r.a = lp.a;
    }
    void block()
    {
        float span = length * 0.001f * fs() / (float)TAPS;
        for (int k = 0; k < TAPS; k++) d[k] = (uint32_t)(span * ((float)k + AT[k])) + 1;
        gd.to(os::lin(diffusion, 0.4f, 0.75f));
        gd.glide(glide_k());
    }
    float sample(float in)
    {
        float level = ramp(mix), g = gd;
        float x = diffuse(in, g), l = 0.0f;
        #pragma GCC unroll 8
        for (int k = 0; k < TAPS; k++) l += gl[k] * t.rd(L.o[0] + d[k]);
        l = t.ap(L.o[5], (uint32_t)POST[1], t.ap(L.o[4], (uint32_t)POST[0], l, 0.6f), 0.6f);
        t.wr(L.o[0], x);
        t.step();
        return lp_l.tick(l) * level;
    }
    void sample(float &left, float &right)
    {
        float level = ramp(mix), g = gd;
        float x = diffuse(0.5f * (left + right), g), l = 0.0f, r = 0.0f;
        #pragma GCC unroll 8
        for (int k = 0; k < TAPS; k++) { float v = t.rd(L.o[0] + d[k]); l += gl[k] * v; r += gr[k] * v; }
        l = t.ap(L.o[5], (uint32_t)POST[1], t.ap(L.o[4], (uint32_t)POST[0], l, 0.6f), 0.6f);
        r = t.ap(L.o[7], (uint32_t)POST[3], t.ap(L.o[6], (uint32_t)POST[2], r, 0.6f), 0.6f);
        t.wr(L.o[0], x);
        t.step();
        left = lp_l.tick(l) * level;
        right = lp_r.tick(r) * level;
    }
    float diffuse(float in, float g)
    {
        float x = low_cut.tick(in);
        #pragma GCC unroll 3
        for (int j = 0; j < 3; j++) x = t.ap(L.o[1 + j], (uint32_t)DIFF[j], x, g);
        return x;
    }
};
OS_EFFECT(GateVerb)
