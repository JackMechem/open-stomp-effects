/* MT2: a very high-gain metal distortion after the famous black-and-grey pedal: two gain stages, the first
 * clipping softly and the second into hard silicon diodes, with a mid boost before the gain and an active
 * three-band EQ after it whose mid band sweeps. Tight, saturated, with endless sustain. Volts throughout
 * (1.0 = 1 V).
 *
 *   input        a high-pass at 100 Hz (keeps the lows from flubbing at this much gain) and a +9 dB rise at
 *                1 kHz before the gain: what makes palm mutes chug and leads cut
 *   stage 1      10 to 34 dB on one gang of the Dist pot, into a soft clip (diodes in its feedback) at +-0.9 V;
 *                its bandwidth closes from 9 to 6 kHz
 *   between      a 5.5 kHz low-pass, which keeps the second stage's fizz down
 *   stage 2      6 to 30 dB on the other gang, into silicon diodes to ground behind 4.7 k (solved exactly:
 *                os::DiodeClipper)
 *   after        a 6.5 kHz low-pass (two poles), then the EQ: Low, a shelf at 120 Hz; High, a shelf at 3 kHz; Mid,
 *                a peak (Q 1) at Mid Freq, 200 Hz to 5 kHz: each -15 to +15 dB
 *   Level        compensated so that noon matches bypass at any Dist (LOUDNESS, measured on the test recording with
 *                the EQ at its defaults), -15 to +15 dB around that
 *
 * Both stages' clipping run at 4x. */
#pragma once
#include "os/osfx.h"

struct Mt2 : os::Effect<Mt2> {
    static constexpr os::Info info = os::Info{"MT2", os::Kind::Drive}.id("lib.mt2").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob dist{"Dist", 0.0f, 1.0f, 0.6f};
    os::Knob low{"Low", -15.0f, 15.0f, 3.0f, os::Unit::dB};
    os::Knob high{"High", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob mid_freq{"Mid Freq", 200.0f, 5000.0f, 800.0f, os::Unit::Hz, os::Taper::Log};

    /* dB to add at Dist 0, 1/4, 1/2, 3/4, 1 for Level at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-14.02f, -16.37f, -17.24f, -17.45f, -17.56f};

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
    os::Biquad push, post, lows, highs, mids;
    os::LowPass1 bandwidth;
    os::LowPass1 between;                                      /* (at 4x) */
    Up4 up;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Smooth gain1, gain2, out;

    void init(os::Host &)
    {
        input.set(100.0f, fs());
        push.peak(1000.0f, 0.7f, 9.0f, fs());
        between.set(5500.0f, 4.0f * fs());
        post.lowpass(6500.0f, 0.70710678f, fs());
        diodes.set(4.7e3f, os::diode::Si, 4.0f);
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        input.reset(); push.reset(); post.reset(); lows.reset(); highs.reset(); mids.reset(); bandwidth.reset();
        between.reset(); up.reset(); dc.reset(); gain1.reset(); gain2.reset(); out.reset();
    }
    void knobs_changed()
    {
        gain1.to(os::db_to_gain(os::lin(dist, 10.0f, 34.0f)));
        gain2.to(os::db_to_gain(os::lin(dist, 6.0f, 30.0f)));
        bandwidth.set(os::exp_map(dist, 9000.0f, 6000.0f), fs());
        lows.low_shelf(120.0f, low, fs());
        highs.high_shelf(3000.0f, high, fs());
        mids.peak(mid_freq, 1.0f, mid, fs());
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(LOUDNESS, dist)));
    }
    void block() { gain1.glide(glide_k()); gain2.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = bandwidth.tick(push.tick(input.tick(x[i])) * gain1.at(frac(i)));
        const os::DiodeClipper &d = diodes;
        os::LowPass1 &b = between;
        float g2 = gain2.prev;                                 /* (ramped across the 4n samples) */
        const float dg = (gain2.cur - gain2.prev) / (float)(4 * n);
        up.run(w, n, [&d, &b, &g2, dg](float v) {
            g2 += dg;
            return d.tick(g2 * b.tick(0.9f * os::sat(v * (1.0f / 0.9f))));
        });
        for (int i = 0; i < n; i++) {
            float v = post.tick(dc.tick(w[i]));
            y[i] = mids.tick(highs.tick(lows.tick(v))) * out.at(frac(i));
        }
    }
};
OS_EFFECT(Mt2)
