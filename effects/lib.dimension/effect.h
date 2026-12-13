/* Dimension: a subtle stereo widener in the manner of the Boss DC-2 Dimension C. One bucket-brigade line (BBD) is
 * read at two taps that a single triangle LFO swings in opposite directions around 5.5 ms; each side gets the dry
 * signal, its own tap, and the other tap mixed in upside down. The crossfeed cancels most of each tap's wobble at
 * low frequencies and leaves the bass solid, so the sound gets wide and shimmering without the seasick pitch of a
 * chorus. Four modes, as the pedal's four buttons: each swings the taps further and a little faster.
 *
 * The BBD's character: its input and output filters (a two-pole low-pass at 8 kHz on the way in and on each tap)
 * dull the wet signal, and a soft saturation stands in for its limited headroom. The triangle's corners are rounded
 * by a 4 Hz one-pole, as the RC that follows the real LFO does, so its pitch flips gently at each turn.
 *
 * Stereo: left = dry + tap A - k * tap B, right = dry + tap B - k * tap A; a mono block plays the left side. The
 * taps are fed the two sides' mix; a stereo input's two sides stay apart in the dry path. Mix scales both taps
 * (100 %: the pedal's own blend). */
#pragma once
#include "os/osfx.h"

struct Dimension : os::Effect<Dimension> {
    static constexpr os::Info info = os::Info{"Dimension", os::Kind::Mod}.id("lib.dimension").author("Open Stomp")
                                         .warm(15).stereo();
    static constexpr const char *MODES[4] = {"1", "2", "3", "4"};
    os::Knob mode{"Mode", MODES, 4, 1};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    /* per mode: the LFO's rate (Hz) and how far each tap swings (ms, each way) */
    static constexpr float RATE[4] = {0.25f, 0.3f, 0.36f, 0.5f};
    static constexpr float SWING[4] = {0.4f, 0.7f, 1.0f, 1.4f};
    static constexpr float BASE_MS = 5.5f;
    static constexpr float WET = 0.6f, CROSS = 0.6f;            /* each tap's level, the crossfeed */

    os::Ring line;
    os::Lfo lfo;
    os::Biquad in_lp, out_a, out_b;                            /* the BBD's anti-alias and reconstruction filters */
    os::Smooth swing, rate;                                    /* (a mode change glides: no jump in the delay) */
    float tri = 0.0f, k_round = 0.0f, base = 0.0f, wet = 0.0f, wet_prev = 0.0f, norm = 1.0f, norm_prev = 1.0f;

    void init(os::Host &h)
    {
        line.init(h, 1024);                                    /* 21 ms */
        in_lp.lowpass(8000.0f, 0.707f, fs());
        out_a.lowpass(8000.0f, 0.707f, fs());
        out_b.lowpass(8000.0f, 0.707f, fs());
        lfo.wave = os::Wave::Triangle;
        k_round = 1.0f - os::exp2(-os::two_pi * 4.0f / fs() * 1.44269504f);
        base = BASE_MS * 0.001f * fs();
    }
    void reset()
    {
        line.clear();
        in_lp.reset(); out_a.reset(); out_b.reset();
        lfo.ph = 0.0f;
        tri = 0.0f;
        swing.reset(); rate.reset();
    }
    void block()
    {
        int m = mode.index();
        swing.to(SWING[m] * 0.001f * fs());
        rate.to(RATE[m]);
        swing.glide(glide_k());
        rate.glide(glide_k());
        lfo.block(rate, n(), fs());
        wet_prev = wet;
        norm_prev = norm;
        wet = WET * mix;
        norm = 1.0f / (1.0f + 0.32f * wet);                    /* (level-matched to the dry signal) */
    }
    /* the two taps for this sample, from the mono mix m */
    void taps(float m, float &a, float &b)
    {
        float sw = swing.at(frac());
        tri += (lfo.next() - tri) * k_round;                   /* the triangle, its corners rounded */
        line.push(os::sat(in_lp.tick(m)));                     /* (the BBD's headroom) */
        float d = sw * tri;
        a = out_a.tick(line.read(base + d));
        b = out_b.tick(line.read(base - d));
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float f = frac(), w = wet_prev + (wet - wet_prev) * f, g = norm_prev + (norm - norm_prev) * f, a, b;
        taps(x, a, b);
        return g * (x + w * (a - CROSS * b));
    }
    void sample(float &l, float &r)
    {
        float f = frac(), w = wet_prev + (wet - wet_prev) * f, g = norm_prev + (norm - norm_prev) * f, a, b;
        taps(0.5f * (l + r), a, b);
        l = g * (l + w * (a - CROSS * b));
        r = g * (r + w * (b - CROSS * a));
    }
};
OS_EFFECT(Dimension)
