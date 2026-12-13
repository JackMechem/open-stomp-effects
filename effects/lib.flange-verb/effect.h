/* Flange Verb: a reverb whose tail is swept by a flanger, the EHX Holy Grail's "Flerb". The dry guitar stays clean;
 * only the reverb is flanged, so each note rings out in a slow jet-plane whoosh.
 *
 * The reverb: four short all-pass diffusers into a 4-line feedback delay network (Hadamard mixing, damped at
 * 5 kHz, two lines wobbling slowly), decaying in Decay. The flanger: the reverb's output into a short line read
 * 0.25 .. 0.25 + 4.5 ms back, swept by a triangle in ratios (so the comb moves evenly up and down in pitch), fed
 * back positively for the jet sound, and added to the reverb.
 *
 *   Decay   the reverb's decay time (-60 dB), 0.6 .. 8 s
 *   Rate    the sweep's speed, 0.05 .. 3 Hz
 *   Depth   how wide the sweep is (its longest delay 0.3 .. 4.75 ms) and how much is fed back (0.3 .. 0.7)
 *   Mix     the flanged reverb's level (the dry signal always passes)
 *
 * Memory: the network, diffusers and flanger lines in one ring of 16,384 samples, addressed from a pointer that
 * steps back a sample each sample. Stereo: fed the mix of both sides; the right side is another orthogonal mix of
 * the four lines, through its own flanger swept the other way (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

namespace flange_verb {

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

} // namespace flange_verb

struct FlangeVerb : os::Effect<FlangeVerb> {
    static constexpr os::Info info = os::Info{"Flange Verb", os::Kind::Reverb}.id("lib.flange-verb")
                                         .author("Open Stomp").ring_out().stereo();
    os::Knob decay{"Decay", 0.6f, 8.0f, 2.5f, os::Unit::None, os::Taper::Log};
    os::Knob rate{"Rate", 0.05f, 3.0f, 0.25f, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.4f, os::Unit::Percent};

    static constexpr int LINES[4] = {1693, 2111, 2539, 2963}, DIFF[4] = {142, 107, 379, 277};
    static constexpr int WOB = 12, FL = 240;                            /* the wobble's room; a flanger line, 5 ms */
    static constexpr int SIZES[10] = {LINES[0] + WOB, LINES[1], LINES[2] + WOB, LINES[3], DIFF[0], DIFF[1], DIFF[2],
                                      DIFF[3], FL, FL};
    static constexpr flange_verb::Layout<10> L = flange_verb::lay(SIZES, 0);
    static_assert(L.o[9] + FL + 2 <= 16384, "the ring holds every line");
    flange_verb::Tank<16384> t;
    float g[4] = {}, z[4] = {}, fb = 0.5f, a = 0.5f;
    float dl0 = 0, dl1 = 0, dr0 = 0, dr1 = 0;                           /* the flangers' delays, block start and end */
    os::Lfo sweep, sweep_r, wob1, wob2;
    os::Smooth t60;
    os::HighPass1 low_cut;

    void init(os::Host &h)
    {
        t.init(h);
        low_cut.set(30.0f, fs());
        os::LowPass1 lp;
        lp.set_fast(5000.0f, fs());
        a = lp.a;
        sweep.wave = sweep_r.wave = os::Wave::Triangle;
        sweep_r.ph = 0.5f;
        wob2.ph = 0.4f;
        dl1 = dr1 = flange(0.0f);
    }
    void reset()
    {
        t.clear();
        for (int j = 0; j < 4; j++) z[j] = 0.0f;
        low_cut.reset();
    }
    float flange(float s) const                                         /* a sweep's place (-1 .. 1) to its delay */
    {
        float most = 0.3f + 4.45f * depth;                              /* ms */
        return 0.25f * os::exp2(os::log2(most / 0.25f) * (0.5f + 0.5f * s)) * 0.001f * fs();
    }
    void block()
    {
        t60.to(decay);
        t60.glide(glide_k());
        for (int j = 0; j < 4; j++) g[j] = os::decay_gain(LINES[j], t60, fs());
        fb = 0.3f + 0.4f * depth;
        sweep.block(rate, n(), fs());
        sweep_r.block(rate, n(), fs());
        dl0 = dl1; dl1 = flange(sweep.now() + sweep.d * (float)n());
        dr0 = dr1; dr1 = flange(sweep_r.now() + sweep_r.d * (float)n());
        wob1.block(0.6f, n(), fs());
        wob2.block(0.83f, n(), fs());
    }
    float sample(float in)
    {
        float level = ramp(mix), f = frac(), l, r;
        tick(in, l, r);
        float y = flanger(L.o[8], l, dl0 + (dl1 - dl0) * f);
        t.step();
        return y * level;
    }
    void sample(float &left, float &right)
    {
        float level = ramp(mix), f = frac(), l, r;
        tick(0.5f * (left + right), l, r);
        float yl = flanger(L.o[8], l, dl0 + (dl1 - dl0) * f), yr = flanger(L.o[9], r, dr0 + (dr1 - dr0) * f);
        t.step();
        left = yl * level;
        right = yr * level;
    }
    float flanger(uint32_t o, float x, float d)                         /* (before the ring steps) */
    {
        float y = t.rdf(o, d), v = x + fb * y;
        t.wr(o, v);
        return 0.6f * (x + y);
    }
    void tick(float in, float &l, float &r)                             /* the reverb: its two outputs */
    {
        /* (members into locals first: after a write to a line the compiler would read them again) */
        float x = low_cut.tick(in) * 0.5f, w1 = wob1.next(), w2 = wob2.next(), aa = a, zz[4], gg[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { zz[j] = z[j]; gg[j] = g[j]; }
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) x = t.ap(L.o[4 + j], (uint32_t)DIFF[j], x, j < 2 ? 0.7f : 0.6f);
        float o[4];
        o[0] = t.rdf(L.o[0], (float)LINES[0] + 6.0f + 5.0f * w1);
        o[1] = t.rd(L.o[1] + (uint32_t)LINES[1]);
        o[2] = t.rdf(L.o[2], (float)LINES[2] + 6.0f + 5.0f * w2);
        o[3] = t.rd(L.o[3] + (uint32_t)LINES[3]);
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { zz[j] += aa * (o[j] - zz[j]); o[j] = zz[j] * gg[j]; }
        float s0 = o[0] + o[1], s1 = o[0] - o[1], s2 = o[2] + o[3], s3 = o[2] - o[3];   /* Hadamard, / 2 */
        t.wr(L.o[0], x + 0.5f * (s0 + s2));
        t.wr(L.o[1], x + 0.5f * (s1 + s3));
        t.wr(L.o[2], x + 0.5f * (s0 - s2));
        t.wr(L.o[3], x + 0.5f * (s1 - s3));
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) z[j] = zz[j];
        l = (zz[0] - zz[1] + zz[2] - zz[3]) * 0.8f;
        r = (zz[0] + zz[1] - zz[2] - zz[3]) * 0.8f;
    }
};
OS_EFFECT(FlangeVerb)
