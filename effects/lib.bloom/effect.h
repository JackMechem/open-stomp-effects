/* Bloom: a reverb that swells up after the note instead of starting at once. The guitar first goes through a "bloom"
 * section: three long all-pass diffusers and a delay in a loop, which smear each note over Length and send it round
 * again (Feedback), so the sound fed onward keeps growing for a while after the pick. Only that section feeds the
 * reverb proper: a 4-line feedback delay network (Hadamard mixing, damped, two lines wobbling slowly) that decays in
 * Decay. The reverb integrates what the bloom section hands it, so its level rises over about Length (longer with
 * more Feedback) and then dies away: two decays in a row, the second one slower.
 *
 *   Decay      the network's decay time (-60 dB), 1 .. 20 s
 *   Length     the bloom loop's length, 100 .. 600 ms: the three diffusers and the delay share it (17, 23, 29 and
 *              31 %). Moving it slides the taps smoothly (fractional reads, ramped per sample)
 *   Feedback   how much of the bloom loop goes round again (0 .. 0.9): more swells for longer
 *   Tone       the damping low-pass in both loops, 1.2 .. 9.6 kHz
 *   Mix        the reverb's level (the dry signal always passes)
 *
 * Memory: the bloom section in one ring (32,768 samples), the network and its input diffusers in another (16,384):
 * every line of a ring is a stretch of it, addressed from one pointer that steps back a sample each sample, the way
 * a reverb chip addresses its memory. Stereo: fed the mix of both sides; the right side is another orthogonal mix
 * of the four lines (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

namespace bloom {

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

} // namespace bloom

struct Bloom : os::Effect<Bloom> {
    static constexpr os::Info info = os::Info{"Bloom", os::Kind::Reverb}.id("lib.bloom").author("Open Stomp").ring_out()
                                         .stereo();
    os::Knob decay{"Decay", 1.0f, 20.0f, 6.0f, os::Unit::None, os::Taper::Log};
    os::Knob length{"Length", 100.0f, 600.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob feedback{"Feedback", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.4f, os::Unit::Percent};

    static constexpr int LINES[4] = {2203, 2719, 3191, 3739}, DIFF[2] = {142, 107};
    static constexpr float SHARE[4] = {0.17f, 0.23f, 0.29f, 0.31f};    /* the bloom loop: three diffusers, a delay */
    static constexpr int WOB = 12;                                      /* the wobbling lines' room */
    static constexpr int BLOOM_MOST = 28800 + 4;                        /* 600 ms */
    static constexpr int BLOOM[4] = {(int)(SHARE[0] * BLOOM_MOST) + 2, (int)(SHARE[1] * BLOOM_MOST) + 2,
                                     (int)(SHARE[2] * BLOOM_MOST) + 2, (int)(SHARE[3] * BLOOM_MOST) + 2};
    static constexpr int NET[6] = {LINES[0] + WOB, LINES[1] + WOB, LINES[2] + WOB, LINES[3] + WOB, DIFF[0], DIFF[1]};
    static constexpr bloom::Layout<4> BL = bloom::lay(BLOOM, 0);
    static constexpr bloom::Layout<6> NL = bloom::lay(NET, 0);           /* the reverb's ring: lines, then diffusers */
    static_assert(BL.o[3] + BLOOM[3] + 2 <= 32768 && NL.o[5] + DIFF[1] + 2 <= 16384, "the rings hold every line");
    bloom::Tank<32768> bt;                                              /* the bloom section */
    bloom::Tank<16384> rt;                                              /* the reverb */
    float g[4] = {}, z[4] = {}, bz = 0.0f;                              /* line gains, damping states; the bloom loop's */
    float d0[4] = {}, d1[4] = {};                                       /* the bloom taps, last block's and this one's */
    os::Lfo wob1, wob2;
    os::Smooth t60, damp{0.3f};
    os::HighPass1 low_cut;                                              /* (the loops' gain at DC is high: keep it out) */
    float fb = 0.0f, fb0 = 0.0f;

    void init(os::Host &h)
    {
        bt.init(h);
        rt.init(h);
        wob2.ph = 0.4f;
        low_cut.set(30.0f, fs());
        taps(d0);
    }
    void reset()
    {
        bt.clear();
        rt.clear();
        for (int j = 0; j < 4; j++) z[j] = 0.0f;
        bz = 0.0f;
        low_cut.reset();
        taps(d0);
    }
    void taps(float *d) { for (int j = 0; j < 4; j++) d[j] = SHARE[j] * length * 0.001f * fs(); }
    void block()
    {
        for (int j = 0; j < 4; j++) d0[j] = d1[j];
        taps(d1);
        t60.to(decay);
        t60.glide(glide_k());
        for (int j = 0; j < 4; j++) g[j] = os::decay_gain(LINES[j], t60, fs());
        os::LowPass1 lp;
        lp.set_fast(1200.0f * os::exp2(3.0f * tone), fs());
        damp.to(lp.a);
        damp.glide(glide_k());
        fb0 = fb;
        fb = 0.9f * feedback;
        wob1.block(0.5f, n(), fs());
        wob2.block(0.71f, n(), fs());
    }
    float sample(float in)
    {
        float level = ramp(mix);
        tick(in);
        return (z[0] - z[1] + z[2] - z[3]) * 0.6f * level;
    }
    void sample(float &l, float &r)
    {
        float level = ramp(mix);
        tick(0.5f * (l + r));
        l = (z[0] - z[1] + z[2] - z[3]) * 0.6f * level;
        r = (z[0] + z[1] - z[2] - z[3]) * 0.6f * level;
    }
    void tick(float in)
    {
        /* (members into locals first: after a write to a line the compiler would read them again) */
        float f = frac(), a = damp, k = fb0 + (fb - fb0) * f, w1 = wob1.next(), w2 = wob2.next();
        float d[4], zz[4], gg[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { d[j] = d0[j] + (d1[j] - d0[j]) * f; zz[j] = z[j]; gg[j] = g[j]; }
        float x = low_cut.tick(in) + k * bz, b = bz;
        /* the bloom loop: three all-passes, then the delay, damped, back to the start */
        #pragma GCC unroll 3
        for (int j = 0; j < 3; j++) {
            float y = bt.rdf(BL.o[j], d[j]), v = x + 0.6f * y;
            bt.wr(BL.o[j], v);
            x = y - 0.6f * v;
        }
        float bloom = x;
        b += a * (bt.rdf(BL.o[3], d[3]) - b);
        bt.wr(BL.o[3], x);
        bt.step();
        /* the reverb: two short diffusers, then the network */
        #pragma GCC unroll 2
        for (int j = 0; j < 2; j++) {
            float y = rt.rd(NL.o[4 + j] + (uint32_t)DIFF[j]), v = bloom + 0.6f * y;
            rt.wr(NL.o[4 + j], v);
            bloom = y - 0.6f * v;
        }
        float o[4];
        o[0] = rt.rdf(NL.o[0], (float)LINES[0] + 6.0f + 5.0f * w1);
        o[1] = rt.rd(NL.o[1] + (uint32_t)LINES[1]);
        o[2] = rt.rdf(NL.o[2], (float)LINES[2] + 6.0f + 5.0f * w2);
        o[3] = rt.rd(NL.o[3] + (uint32_t)LINES[3]);
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { zz[j] += a * (o[j] - zz[j]); o[j] = zz[j] * gg[j]; }
        float s0 = o[0] + o[1], s1 = o[0] - o[1], s2 = o[2] + o[3], s3 = o[2] - o[3];   /* Hadamard, / 2 */
        float x0 = bloom * 0.5f;
        rt.wr(NL.o[0], x0 + 0.5f * (s0 + s2));
        rt.wr(NL.o[1], x0 + 0.5f * (s1 + s3));
        rt.wr(NL.o[2], x0 + 0.5f * (s0 - s2));
        rt.wr(NL.o[3], x0 + 0.5f * (s1 - s3));
        rt.step();
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) z[j] = zz[j];
        bz = b;
    }
};
OS_EFFECT(Bloom)
