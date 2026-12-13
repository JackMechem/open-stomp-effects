/* ODB3: a bass overdrive with a clean blend (a Boss ODB-3): a hard, buzzy drive mixed with the clean bass by a
 * Balance knob, so the bottom stays as full as you like however much grit is on top, then a two-band EQ on the mix.
 * Volts throughout (1.0 = 1 V).
 *
 *   clean       the bass as it comes in, delayed to line up with the drive
 *   drive       the lows below 120 Hz held back to a third (the fundamental would only muddy the clipping; the
 *               clean side carries it), an op-amp gain stage of 10 to 50 dB whose bandwidth closes at 5 kHz, then
 *               a hard, lopsided clip (a transistor stage pushed past its rails: the even harmonics give the
 *               original's fuzzy buzz), then a resonant low-pass at 3.2 kHz that leaves a honking upper-mid peak
 *               and takes the fizz off. The drive side is levelled (a table over Gain, measured on a bass
 *               recording), so Balance crossfades two sides about as loud as each other
 *   Balance     the clean side against the drive side: 0 all clean, 1 all drive
 *   Hi, Lo      the EQ on the mix, as on the original: Lo a shelf at 100 Hz, Hi a shelf at 2.5 kHz, -15 to +15 dB
 *   Level       the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The clipping runs at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Odb3 : os::Effect<Odb3> {
    static constexpr os::Info info = os::Info{"ODB3", os::Kind::Drive}.id("lib.odb3").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob balance{"Balance", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.5f};
    os::Knob hi{"Hi", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob lo{"Lo", -15.0f, 15.0f, 0.0f, os::Unit::dB};

    /* dB to add to the drive side at Gain 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side */
    static constexpr float LOUDNESS[5] = {-6.04f, -11.86f, -14.54f, -15.77f, -16.26f};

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

    /* The clean part's delay, lining it up with what went through Up4 (3.64 samples there, flat within 0.2 to
     * 8 kHz, measured): two samples and a first-order all-pass of 1.64 (Thiran). */
    struct Align {
        float d0 = 0.0f, d1 = 0.0f, z = 0.0f;
        static constexpr float A = -0.2481f;                  /* (1 - 1.64) / (1 + 1.64), rounded to the fit */
        void reset() { d0 = d1 = z = 0.0f; }
        float tick(float x)
        {
            float v = d1, y = A * v + z;
            z = v - A * y;
            d1 = d0; d0 = x;
            return y;
        }
    };

    os::LowPass1 thin, opamp;
    os::Biquad top, eq_lo, eq_hi;
    Up4 up;
    Align align;
    os::DcBlock dc;
    os::Smooth drive, wet, out;

    void init(os::Host &)
    {
        thin.set(120.0f, fs());
        opamp.set(5000.0f, fs());
        top.lowpass(3200.0f, 1.1f, fs());
    }
    void knobs_changed()
    {
        drive.to(os::db_to_gain(os::lin(gain, 10.0f, 50.0f)));
        wet.to(os::db_to_gain(os::table(LOUDNESS, gain)));
        eq_lo.low_shelf(100.0f, lo, fs());
        eq_hi.high_shelf(2500.0f, hi, fs());
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { drive.glide(glide_k()); wet.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = x[i] - 0.67f * thin.tick(x[i]);          /* a third of the lows */
            w[i] = opamp.tick(v * drive.at(frac(i)));
        }
        /* the clip: hard, 1 V up, 0.6 V down, with a short knee */
        up.run(w, n, [](float v) { return os::asym_clip(v, 0.7f, 0.5f, 0.6f); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), b = ramp(balance, i);
            float d = top.tick(dc.tick(w[i])) * wet.at(f), c = align.tick(x[i]);
            float m = c + (d - c) * b;
            y[i] = eq_hi.tick(eq_lo.tick(m)) * out.at(f);
        }
    }
};
OS_EFFECT(Odb3)
