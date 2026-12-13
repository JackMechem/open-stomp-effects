/* Cloud: a huge, diffuse ambient wash. The guitar is smeared first by four long all-pass diffusers (21 to 69 ms each),
 * so a pick never arrives as a pick but as a cloud that blooms in over a moment; then it fills a 4-line feedback
 * delay network whose lines are long (94 to 146 ms) and each carry an all-pass of their own, which makes the echo
 * density climb quickly into a smooth wash. Every line wobbles slowly, at its own rate, which keeps a long tail from
 * ringing metallic and gives it a gentle chorus.
 *
 *   Decay       the network's decay time (-60 dB), 2 .. 40 s: from a big room to an almost endless pad
 *   Diffusion   the input diffusers' gain, 0.3 .. 0.75: low keeps the attack, high blurs it into the cloud
 *   Tone        the damping low-pass in the loop, 1 .. 8 kHz (its highs die away sooner)
 *   Mod         how far the lines wobble, up to 12 samples each way
 *   Mix         the reverb's level (the dry signal always passes)
 *
 * Memory: the network in one ring (32,768 samples), the diffusers in another (16,384); every line of a ring is a
 * stretch of it, addressed from one pointer that steps back a sample each sample, the way a reverb chip addresses
 * its memory. Stereo: fed the mix of both sides; the right side is another orthogonal mix of the four lines (a mono
 * block: the left alone). */
#pragma once
#include "os/osfx.h"

namespace cloud {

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

} // namespace cloud

struct Cloud : os::Effect<Cloud> {
    static constexpr os::Info info = os::Info{"Cloud", os::Kind::Reverb}.id("lib.cloud").author("Open Stomp").ring_out()
                                         .stereo();
    os::Knob decay{"Decay", 2.0f, 40.0f, 12.0f, os::Unit::None, os::Taper::Log};
    os::Knob diffusion{"Diffusion", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.45f};
    os::Knob mod{"Mod", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.35f, os::Unit::Percent};

    static constexpr int LINES[4] = {4513, 5297, 6131, 7019}, LOOP_AP[4] = {691, 863, 1049, 1223};
    static constexpr int DIFF[4] = {1031, 1559, 2411, 3307};
    static constexpr float RATE[4] = {0.31f, 0.43f, 0.57f, 0.67f};    /* each line's wobble, Hz */
    static constexpr int WOB = 26;                                      /* the wobbling lines' room (2 + 24) */
    static constexpr int NET[8] = {LINES[0] + WOB, LINES[1] + WOB, LINES[2] + WOB, LINES[3] + WOB,
                                   LOOP_AP[0], LOOP_AP[1], LOOP_AP[2], LOOP_AP[3]};
    static constexpr cloud::Layout<8> NL = cloud::lay(NET, 0);                        /* the network's ring: lines, then all-passes */
    static constexpr cloud::Layout<4> DL = cloud::lay(DIFF, 0);
    static_assert(NL.o[7] + LOOP_AP[3] + 2 <= 32768 && DL.o[3] + DIFF[3] + 2 <= 16384, "the rings hold every line");
    cloud::Tank<32768> nt;                                                     /* the network */
    cloud::Tank<16384> dt;                                                     /* the diffusers */
    float g[4] = {}, z[4] = {};
    os::Lfo wob[4];
    os::Smooth t60, damp{0.3f}, gd{0.6f}, depth{0.0f};
    os::HighPass1 low_cut;                                              /* (the loop's gain at DC is high: keep it out) */

    void init(os::Host &h)
    {
        nt.init(h);
        dt.init(h);
        for (int j = 0; j < 4; j++) wob[j].ph = 0.25f * (float)j;
        low_cut.set(30.0f, fs());
    }
    void reset()
    {
        nt.clear();
        dt.clear();
        for (int j = 0; j < 4; j++) z[j] = 0.0f;
        low_cut.reset();
    }
    void block()
    {
        float k = glide_k();
        t60.to(decay);
        t60.glide(k);
        for (int j = 0; j < 4; j++) g[j] = os::decay_gain(LINES[j] + LOOP_AP[j] + 2, t60, fs());   /* (a pass: line + all-pass) */
        os::LowPass1 lp;
        lp.set_fast(1000.0f * os::exp2(3.0f * tone), fs());
        damp.to(lp.a);
        damp.glide(k);
        gd.to(os::lin(diffusion, 0.3f, 0.75f));
        gd.glide(k);
        depth.to(12.0f * mod);
        depth.glide(k);
        for (int j = 0; j < 4; j++) wob[j].block(RATE[j], n(), fs());
    }
    float sample(float in)
    {
        float level = ramp(mix);
        tick(in);
        return (z[0] - z[1] + z[2] - z[3]) * 0.7f * level;
    }
    void sample(float &l, float &r)
    {
        float level = ramp(mix);
        tick(0.5f * (l + r));
        l = (z[0] - z[1] + z[2] - z[3]) * 0.7f * level;
        r = (z[0] + z[1] - z[2] - z[3]) * 0.7f * level;
    }
    void tick(float in)
    {
        /* (members into locals first: after a write to a line the compiler would read them again) */
        float a = damp, gdiff = gd, dep = depth, w[4], zz[4], gg[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { w[j] = (float)(LINES[j] + 13) + dep * wob[j].next(); zz[j] = z[j]; gg[j] = g[j]; }
        /* the input diffusers: the attack smeared into a cloud */
        float x = low_cut.tick(in) * 0.5f;
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) x = dt.ap(DL.o[j], (uint32_t)DIFF[j], x, gdiff);
        dt.step();
        /* the network: each line read where it wobbles to, through its own all-pass, damped and scaled */
        float o[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) {
            float y = nt.ap(NL.o[4 + j], (uint32_t)LOOP_AP[j], nt.rdf(NL.o[j], w[j]), 0.5f);
            zz[j] += a * (y - zz[j]);
            o[j] = zz[j] * gg[j];
        }
        float s0 = o[0] + o[1], s1 = o[0] - o[1], s2 = o[2] + o[3], s3 = o[2] - o[3];   /* Hadamard, / 2 */
        nt.wr(NL.o[0], x + 0.5f * (s0 + s2));
        nt.wr(NL.o[1], x + 0.5f * (s1 + s3));
        nt.wr(NL.o[2], x + 0.5f * (s0 - s2));
        nt.wr(NL.o[3], x + 0.5f * (s1 - s3));
        nt.step();
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) z[j] = zz[j];
    }
};
OS_EFFECT(Cloud)
