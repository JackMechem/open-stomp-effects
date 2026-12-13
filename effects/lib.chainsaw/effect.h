/* Chainsaw: the Swedish death-metal buzz saw. A heavy-metal distortion pedal of the 1980s (two op-amp gain stages,
 * each into hard silicon diodes) whose "color mix" EQ after the clipping is set as that scene set it: both bands
 * full up. That puts huge peaks in the lows and the upper mids over a hollow middle: the roaring, grinding tone of
 * the early-90s Stockholm records. Volts throughout (1.0 = 1 V).
 *
 *   input        a high-pass at 60 Hz
 *   stage 1      12 to 40 dB on Dist, its bandwidth closing from 10 to 5 kHz; the op-amp swings about +-3.8 V;
 *                then silicon diodes to ground behind 2.2 k (solved exactly: os::DiodeClipper)
 *   stage 2      a coupling cap (150 Hz), 12 dB more, and the same diodes again: the fizz and the buzz
 *   color mix    Low: a peak at 100 Hz (Q 0.9); High: peaks at 1.1 kHz (Q 1.4) and 3.2 kHz (Q 1.6, two thirds
 *                as much). Each -12 dB (down) through flat (noon) to +15 dB (up), the default: the chainsaw.
 *                Then a fixed 8 kHz low-pass (two poles).
 *   Level        compensated so that noon matches bypass at any Dist (LOUDNESS, measured on the test recording with
 *                both bands up), and for most of what the color mix adds or takes away, -15 to +15 dB around that
 *
 * Both clipping stages run at 4x. */
#pragma once
#include "os/osfx.h"

struct Chainsaw : os::Effect<Chainsaw> {
    static constexpr os::Info info = os::Info{"Chainsaw", os::Kind::Drive}.id("lib.chainsaw").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob low{"Low", 0.0f, 1.0f, 1.0f};
    os::Knob high{"High", 0.0f, 1.0f, 1.0f};
    os::Knob dist{"Dist", 0.0f, 1.0f, 0.8f};

    /* the color mix's loudness against both bands up, at Low 0, 1/2, 1 (rows) and High 0, 1/2, 1 (measured at Dist
     * 0.8 on the test recording): three quarters of it is taken out */
    static constexpr float COLOR[3][3] = {{-14.20f, -9.90f, -0.93f}, {-12.76f, -9.15f, -0.68f}, {-8.49f, -6.58f, 0.00f}};
    static float bilinear(const float (&t)[3][3], float a, float b)
    {
        float u = os::clamp(a, 0.0f, 1.0f) * 2.0f, v = os::clamp(b, 0.0f, 1.0f) * 2.0f;
        int i = u >= 1.0f ? 1 : 0, j = v >= 1.0f ? 1 : 0;
        u -= (float)i; v -= (float)j;
        float r0 = t[i][j] + (t[i][j + 1] - t[i][j]) * v, r1 = t[i + 1][j] + (t[i + 1][j + 1] - t[i + 1][j]) * v;
        return r0 + (r1 - r0) * u;
    }
    /* dB to add at Dist 0, 1/4, 1/2, 3/4, 1 for Level at noon to match bypass (both bands up) */
    static constexpr float LOUDNESS[5] = {-24.58f, -25.76f, -26.21f, -26.38f, -26.47f};

    /* 4x oversampling around the clipping: two polyphase IIR half-band stages, each two chains of first-order
     * all-passes (Valenzuela and Constantinides' design, the formulas as in Laurent de Soras' HIIR; coefficients
     * worked out offline). 48 -> 96 kHz: flat to 20 kHz, -88 dB from 28 kHz; 96 -> 192 kHz: -85 dB from 76 kHz.
     * About a third of os::Oversample4's cost; its phase bends near 20 kHz, which a drive doesn't mind. */
    struct Up4 {
        template <int N> struct Chain {
            float x1[N] = {}, y1[N] = {};
            float tick(const float (&a)[N], float x)
            {
                for (int i = 0; i < N; i++) { float y = a[i] * (x - y1[i]) + x1[i]; x1[i] = x; y1[i] = y; x = y; }
                return x;
            }
        };
        static constexpr float A1[4] = {0.0506389195f, 0.3589579757f, 0.6914925242f, 0.9414809388f};
        static constexpr float B1[3] = {0.1842043130f, 0.5353462365f, 0.8238403803f};
        static constexpr float A2[2] = {0.0606901310f, 0.4743376600f};
        static constexpr float B2[2] = {0.2280113759f, 0.7955654776f};
        Chain<4> ua1, da1;
        Chain<3> ub1, db1;
        Chain<2> ua2, ub2, da2, db2;
        void reset() { *this = Up4(); }
        template <class F> void run(float *w, int n, F f)
        {
            for (int i = 0; i < n; i++) {
                float e = ua1.tick(A1, w[i]), o = ub1.tick(B1, w[i]);             /* 96 kHz */
                float s0 = f(ua2.tick(A2, e)), s1 = f(ub2.tick(B2, e));            /* 192 kHz, shaped */
                float s2 = f(ua2.tick(A2, o)), s3 = f(ub2.tick(B2, o));
                float d0 = 0.5f * (da2.tick(A2, s1) + db2.tick(B2, s0));           /* back to 96 kHz */
                float d1 = 0.5f * (da2.tick(A2, s3) + db2.tick(B2, s2));
                w[i] = 0.5f * (da1.tick(A1, d1) + db1.tick(B1, d0));               /* and 48 kHz */
            }
        }
    };

    os::HighPass1 input;
    os::LowPass1 bandwidth;
    os::HighPass1 coupling;                                    /* (at 4x) */
    Up4 up;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Biquad lows, mids, highs, top;
    os::Smooth gain, out;

    static float band(float k) { return k < 0.5f ? os::lin(2.0f * k, -12.0f, 0.0f) : os::lin(2.0f * k - 1.0f, 0.0f, 15.0f); }

    void init(os::Host &)
    {
        input.set(60.0f, fs());
        coupling.set(150.0f, 4.0f * fs());
        top.lowpass(8000.0f, 0.70710678f, fs());
        diodes.set(2.2e3f, os::diode::Si, 4.0f);
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        input.reset(); bandwidth.reset(); top.reset(); coupling.reset(); up.reset(); dc.reset(); lows.reset();
        mids.reset(); highs.reset(); gain.reset(); out.reset();
    }
    void knobs_changed()
    {
        float lo = band(low), hi = band(high);
        gain.to(os::db_to_gain(os::lin(dist, 12.0f, 40.0f)));
        bandwidth.set(os::exp_map(dist, 10000.0f, 5000.0f), fs());
        lows.peak(100.0f, 0.9f, lo, fs());
        mids.peak(1100.0f, 1.4f, hi, fs());
        highs.peak(3200.0f, 1.6f, hi * 0.667f, fs());
        float eq = -0.75f * bilinear(COLOR, low, high);
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(LOUDNESS, dist) + eq));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = bandwidth.tick(input.tick(x[i]) * gain.at(frac(i)));
        const os::DiodeClipper &d = diodes;
        os::HighPass1 &c = coupling;
        up.run(w, n, [&d, &c](float v) {
            float s = d.tick(3.8f * os::knee_clip(v * (1.0f / 3.8f), 0.85f));
            return d.tick(4.0f * c.tick(s));
        });
        for (int i = 0; i < n; i++) {
            float v = dc.tick(w[i]);
            y[i] = top.tick(highs.tick(mids.tick(lows.tick(v)))) * out.at(frac(i));
        }
    }
};
OS_EFFECT(Chainsaw)
