/* Slo: a dark, slow, heavily modulated reverb with three textures, after the Walrus Audio Slo. Its core: four long
 * all-pass diffusers (so the reverb builds slowly rather than answering the pick), then a 4-line feedback delay
 * network (Hadamard mixing) whose lines are 58 .. 100 ms long and all four wobble, a quarter turn apart, by the
 * modulation; a low-pass in the loop and another on the output (Filter) keep it dark. X does a different job in
 * each mode, as on the original:
 *
 *   Dark    an octave below the guitar feeds the reverb too (X: its level). The octave: a two-head pitch shifter
 *           (43 ms window) on the guitar, low-passed at 1.5 kHz; its warble disappears into the reverb
 *   Rise    an auto-swell on what feeds the reverb: each new note (a fast peak follower jumping above twice a slow
 *           one) starts the reverb's input from silence and swells it in over X (0.1 .. 4 s)
 *   Dream   a lush, longer reverb (the decay doubled, up to 30 s) with a vibrato over the trail (X: its depth, up to
 *           +-0.8 ms at 4.5 Hz)
 *
 *   Decay   the decay time (-60 dB), 1 .. 15 s (Dream: up to 30 s)
 *   Filter  the low-passes' corner, 500 Hz .. 8 kHz: lower is darker
 *   Depth   how far the lines wobble, up to 60 samples each way: from still to seasick
 *   Rate    the wobble's speed, 0.1 .. 4 Hz
 *   Wave    its shape: Sine (even), Warp (the pitch jumps up and sinks back slowly, like a warped record), Sink (the
 *           pitch dips and comes back slowly, like a vibrato arm): the lines' delay is a sine with its rising (Warp:
 *           falling) half squeezed into a quarter of the cycle
 *   Mix     the reverb's level (the dry signal always passes)
 *
 * The original's Sustain footswitch has no counterpart (modules have no footswitch). Memory: the network and
 * diffusers in one ring of 32,768 samples, addressed from a pointer that steps back a sample each sample; the
 * shifter's and the vibrato's lines. Stereo: fed the mix of both sides; the right side is another orthogonal mix
 * of the four lines (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

namespace slo {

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

} // namespace slo

struct Slo : os::Effect<Slo> {
    static constexpr os::Info info = os::Info{"Slo", os::Kind::Reverb}.id("lib.slo").author("Open Stomp").ring_out()
                                         .stereo();
    static constexpr const char *MODES[3] = {"Dark", "Rise", "Dream"};
    static constexpr const char *WAVES[3] = {"Sine", "Warp", "Sink"};
    os::Knob mode{"Mode", MODES, 3, 0};
    os::Knob decay{"Decay", 0.0f, 1.0f, 0.55f};
    os::Knob filter{"Filter", 0.0f, 1.0f, 0.4f};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob x_knob{"X", 0.0f, 1.0f, 0.5f};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob rate{"Rate", 0.1f, 4.0f, 0.4f, os::Unit::Hz, os::Taper::Log};
    os::Knob wave{"Wave", WAVES, 3, 2};

    static constexpr int LINES[4] = {2803, 3457, 4127, 4831}, DIFF[4] = {211, 347, 563, 787};
    static constexpr int MOD = 60, ROOM = 2 * MOD + 4;                  /* the wobble, each way; the lines' room */
    static constexpr int SIZES[8] = {LINES[0] + ROOM, LINES[1] + ROOM, LINES[2] + ROOM, LINES[3] + ROOM, DIFF[0], DIFF[1],
                                     DIFF[2], DIFF[3]};
    static constexpr slo::Layout<8> L = slo::lay(SIZES, 0);
    static_assert(L.o[7] + DIFF[3] + 2 <= 32768, "the ring holds every line");
    slo::Tank<32768> t;
    os::Ring oct_line, vib_l, vib_r;
    os::Shifter down;
    os::LowPass1 oct_lp, out_l, out_r;
    os::HighPass1 low_cut;
    os::Envelope fast, slow;
    os::Lfo vib;
    float g[4] = {}, z[4] = {}, m0[4] = {}, m1[4] = {};                 /* line gains, damping; wobble at block ends */
    float ph = 0.0f, damp = 0.5f, oct = 0.0f, vib_depth = 0.0f, out_gain = 1.0f;
    float swell = 1.0f, step = 0.0f, thr = 0.003f;
    int hold = 0;
    os::Smooth t60;

    void init(os::Host &h)
    {
        t.init(h);
        oct_line.init(h, 4096);
        vib_l.init(h, 128);
        vib_r.init(h, 128);
        down.set(0.5f, 2048.0f);
        oct_lp.set(1500.0f, fs());
        low_cut.set(30.0f, fs());
        fast.set(0.3f, 30.0f, fs());
        slow.set(20.0f, 300.0f, fs());
    }
    void reset()
    {
        t.clear();
        oct_line.clear();
        vib_l.clear();
        vib_r.clear();
        for (int j = 0; j < 4; j++) z[j] = 0.0f;
        oct_lp.reset();
        out_l.reset();
        out_r.reset();
        low_cut.reset();
        fast.env = slow.env = 0.0f;
        swell = 1.0f;
    }
    /* a wobble's place (-1 .. 1) at phase p, for the wave shape: Warp and Sink squeeze one half of a sine */
    static float shape(int w, float p)
    {
        float s = w == 1 ? 0.75f : w == 2 ? 0.25f : 0.5f;               /* where the sine's top falls in the cycle */
        float q = p < s ? 0.5f * p / s : 0.5f + 0.5f * (p - s) / (1.0f - s);
        return -os::cos(os::two_pi * q);
    }
    void knobs_changed()
    {
        int m = mode.index();
        os::LowPass1 lp;
        lp.set(500.0f * os::exp2(4.0f * filter), fs());
        damp = lp.a;
        out_l.a = out_r.a = lp.a;
        oct = m == 0 ? 1.6f * x_knob : 0.0f;
        vib_depth = m == 2 ? 0.0008f * fs() * x_knob : 0.0f;
        step = 1000.0f / (os::exp_map(x_knob, 100.0f, 4000.0f) * fs());
        out_gain = m == 0 ? 0.8f : m == 1 ? 1.4f : 0.75f;
    }
    void block()
    {
        t60.to(os::exp_map(decay, 1.0f, 15.0f) * (mode.index() == 2 ? 2.0f : 1.0f));
        t60.glide(glide_k());
        for (int j = 0; j < 4; j++) g[j] = os::decay_gain(LINES[j] + MOD, t60, fs());
        int w = wave.index();
        float d = (float)MOD * depth;
        for (int j = 0; j < 4; j++) {
            m0[j] = m1[j];
            float p = ph + 0.25f * (float)j;
            m1[j] = (float)(LINES[j] + MOD + 2) + d * shape(w, p >= 1.0f ? p - 1.0f : p);
        }
        ph += rate * (float)n() / fs();
        if (ph >= 1.0f) ph -= 1.0f;
        vib.block(4.5f, n(), fs());
    }
    float feed(float in)                                                /* what goes into the reverb, by mode */
    {
        float x = low_cut.tick(in);
        int m = mode.index();
        if (m == 0) {                                                   /* Dark: the octave below joins it */
            oct_line.push(oct_lp.tick(x));
            return x + oct * down.tick(oct_line);
        }
        if (m == 1) {                                                   /* Rise: every new note swells in */
            float f = fast.tick(x), s = slow.tick(x);
            if (hold > 0) hold--;
            else if (f > thr && f > 2.0f * s) { swell = 0.0f; hold = 3840; }
            swell += step;
            if (swell > 1.0f) swell = 1.0f;
            return x * swell * swell;
        }
        return x;
    }
    float sample(float in)
    {
        float level = ramp(mix) * out_gain, l, r;
        tick(feed(in), l, r);
        if (vib_depth > 0.0f) {
            float v = vib.next();
            vib_l.push(l);
            l = vib_l.read(2.0f + vib_depth * (1.0f + v));
        }
        return out_l.tick(l) * level;
    }
    void sample(float &left, float &right)
    {
        float level = ramp(mix) * out_gain, l, r;
        tick(feed(0.5f * (left + right)), l, r);
        if (vib_depth > 0.0f) {
            float v = vib.next(), d = 2.0f + vib_depth * (1.0f + v);
            vib_l.push(l);
            vib_r.push(r);
            l = vib_l.read(d);
            r = vib_r.read(d);
        }
        left = out_l.tick(l) * level;
        right = out_r.tick(r) * level;
    }
    void tick(float in, float &l, float &r)                             /* the reverb: its two outputs */
    {
        /* (members into locals first: after a write to a line the compiler would read them again) */
        float f = frac(), a = damp, x = in * 0.5f, zz[4], gg[4], d[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) { zz[j] = z[j]; gg[j] = g[j]; d[j] = m0[j] + (m1[j] - m0[j]) * f; }
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) x = t.ap(L.o[4 + j], (uint32_t)DIFF[j], x, 0.65f);
        float o[4];
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) {
            zz[j] += a * (t.rdf(L.o[j], d[j]) - zz[j]);
            o[j] = zz[j] * gg[j];
        }
        float s0 = o[0] + o[1], s1 = o[0] - o[1], s2 = o[2] + o[3], s3 = o[2] - o[3];   /* Hadamard, / 2 */
        t.wr(L.o[0], x + 0.5f * (s0 + s2));
        t.wr(L.o[1], x + 0.5f * (s1 + s3));
        t.wr(L.o[2], x + 0.5f * (s0 - s2));
        t.wr(L.o[3], x + 0.5f * (s1 - s3));
        t.step();
        #pragma GCC unroll 4
        for (int j = 0; j < 4; j++) z[j] = zz[j];
        l = (zz[0] - zz[1] + zz[2] - zz[3]) * 0.8f;
        r = (zz[0] + zz[1] - zz[2] - zz[3]) * 0.8f;
    }
};
OS_EFFECT(Slo)
