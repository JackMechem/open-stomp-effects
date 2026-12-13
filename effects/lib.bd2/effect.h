/* BD2: an amp-like overdrive after the famous blue blues pedal: two discrete op-amp stages (transistors in place of
 * an op-amp chip), the first clipping softly and lopsided, the second into hard silicon diodes. It keeps its lows
 * and its bite from a light edge to a raspy, almost fuzzy grind. Volts throughout (1.0 = 1 V).
 *
 *   stage 1      non-inverting, 6 to 30 dB, on one gang of the dual Gain pot. A cap in its gain leg passes only the
 *                highs, at 320 Hz at the bottom of Gain falling to 90 Hz at the top: more Gain, more bass. Its
 *                bandwidth closes from 12 to 6 kHz.
 *   soft clip    the discrete stage saturates gently and lopsided (0.8 V up, 0.65 V down): even harmonics, the
 *                touch of a tube amp
 *   stage 2      a coupling cap (80 Hz), then 3 to 20 dB on the other gang
 *   hard clip    silicon diodes to ground behind 2.2 k (solved exactly: os::DiodeClipper)
 *   Tone         a high shelf at 1.6 kHz, -12 to +9 dB, then a fixed 7 kHz low-pass (two poles)
 *   Level        compensated so that noon matches bypass at any Gain (LOUDNESS, measured on the test recording),
 *                -15 to +15 dB around that
 *
 * The clipping runs at 4x. */
#pragma once
#include "os/osfx.h"

struct Bd2 : os::Effect<Bd2> {
    static constexpr os::Info info = os::Info{"BD2", os::Kind::Drive}.id("lib.bd2").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.5f};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Level at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-6.74f, -13.00f, -15.75f, -16.96f, -17.68f};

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
    os::LowPass1 leg, bandwidth;
    os::HighPass1 coupling;                                    /* (at 4x) */
    Up4 up;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Biquad shelf, top;
    os::Smooth boost1, gain2, out;

    void init(os::Host &)
    {
        input.set(40.0f, fs());
        coupling.set(80.0f, 4.0f * fs());
        top.lowpass(7000.0f, 0.70710678f, fs());
        diodes.set(2.2e3f, os::diode::Si, 8.0f);
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        input.reset(); leg.reset(); bandwidth.reset(); top.reset(); coupling.reset(); up.reset(); dc.reset();
        shelf.reset(); boost1.reset(); gain2.reset(); out.reset();
    }
    void knobs_changed()
    {
        boost1.to(os::db_to_gain(os::lin(gain, 6.0f, 30.0f)) - 1.0f);
        gain2.to(os::db_to_gain(os::lin(gain, 3.0f, 20.0f)));
        leg.set(os::exp_map(gain, 320.0f, 90.0f), fs());
        bandwidth.set(os::exp_map(gain, 12000.0f, 6000.0f), fs());
        shelf.high_shelf(1600.0f, os::lin(tone, -12.0f, 9.0f), fs());
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(LOUDNESS, gain)));
    }
    void block() { boost1.glide(glide_k()); gain2.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = input.tick(x[i]);
            w[i] = bandwidth.tick(v + boost1.at(frac(i)) * leg.hp(v));
        }
        const os::DiodeClipper &d = diodes;
        os::HighPass1 &c = coupling;
        float g2 = gain2.prev;                                 /* (ramped across the 4n samples) */
        const float dg = (gain2.cur - gain2.prev) / (float)(4 * n);
        up.run(w, n, [&d, &c, &g2, dg](float v) {
            float s = v > 0.0f ? 0.8f * os::sat(v * 1.25f) : 0.65f * os::sat(v * (1.0f / 0.65f));
            g2 += dg;
            return d.tick(g2 * c.tick(s));
        });
        for (int i = 0; i < n; i++) y[i] = top.tick(shelf.tick(dc.tick(w[i]))) * out.at(frac(i));
    }
};
OS_EFFECT(Bd2)
