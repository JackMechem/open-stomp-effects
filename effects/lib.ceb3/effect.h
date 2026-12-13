/* CEB3: a bass chorus (a Boss CEB-3): a bucket-brigade chorus whose effect sound has its lows filtered off, so the
 * bottom of the bass stays dry, solid and centred while the mids and highs shimmer.
 *
 *   Low Filter   a two-pole high-pass (50 Hz .. 1 kHz) in front of the chorus line: below it the bass is heard
 *                only dry, above it the chorus joins in. The dry signal itself is never filtered
 *   BBD          one bucket-brigade line, 7 ms long, swept by a triangle LFO (the Boss chorus's own shape), with
 *                its anti-alias and reconstruction low-passes (two-pole, 6 kHz: a bass chorus is darker than a
 *                guitar's) and its headroom (a soft saturation)
 *   Rate         the LFO, 0.1 to 8 Hz
 *   Depth        how far the delay swings, up to 2.5 ms each way
 *   Level        the effect sound against the dry: 0 is dry only, 100 % both alike (the deepest chorus)
 *
 * Stereo, after the original's two outputs (A: the dry plus the effect; B: the dry plus the effect turned over):
 * the left side is the dry signal plus the line read on the LFO's swing, the right the dry signal plus the line
 * read on the opposite swing, so the two pitches move apart across the speakers. Unlike a turned-over effect,
 * their mix to mono still choruses. The line is fed the two sides' mix; a stereo input's two sides stay apart in
 * the dry path. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct Ceb3 : os::Effect<Ceb3> {
    static constexpr os::Info info = os::Info{"CEB3", os::Kind::Mod}.id("lib.ceb3").author("Open Stomp")
                                         .warm(20).stereo();
    os::Knob level{"Level", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob low{"Low Filter", 50.0f, 1000.0f, 200.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob rate{"Rate", 0.1f, 8.0f, 0.8f, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.6f, os::Unit::Percent};

    static constexpr float BASE_MS = 7.0f, SWING_MS = 2.5f;

    os::Ring line;
    os::Lfo lfo;
    os::Biquad low_cut, in_lp, out_a, out_b;
    os::Smooth swing;
    float base = 0.0f;

    void init(os::Host &h)
    {
        line.init(h, 1024);                                    /* 21 ms */
        in_lp.lowpass(6000.0f, 0.707f, fs());
        out_a.lowpass(6000.0f, 0.707f, fs());
        out_b.lowpass(6000.0f, 0.707f, fs());
        lfo.wave = os::Wave::Triangle;
        base = BASE_MS * 0.001f * fs();
    }
    void reset()
    {
        line.clear();
        low_cut.reset(); in_lp.reset(); out_a.reset(); out_b.reset();
        lfo.ph = 0.0f;
        swing.reset();
    }
    void knobs_changed() { low_cut.highpass(low, 0.707f, fs()); }
    void block()
    {
        swing.to(SWING_MS * 0.001f * fs() * depth);
        swing.glide(glide_k());
        lfo.block(rate, n(), fs());
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float sw = swing.at(frac()), lv = ramp(level), s = lfo.next();
        line.push(os::sat(in_lp.tick(low_cut.tick(x))));
        return x + lv * out_a.tick(line.read(base + sw * s));
    }
    void sample(float &l, float &r)
    {
        float sw = swing.at(frac()), lv = ramp(level), s = lfo.next();
        line.push(os::sat(in_lp.tick(low_cut.tick(0.5f * (l + r)))));
        float a = out_a.tick(line.read(base + sw * s));
        float b = out_b.tick(line.read(base - sw * s));
        l += lv * a;
        r += lv * b;
    }
};
OS_EFFECT(Ceb3)
