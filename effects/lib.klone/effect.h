/* Klone: a transparent overdrive after the most famous boutique pedal of the 1990s: an op-amp drive into germanium
 * diodes, summed with a clean copy of the guitar. Volts throughout (1.0 = 1 V).
 *
 *   clean path   the guitar, untouched, through one gang of the dual Gain pot: full level at the bottom of Gain,
 *                about 0.4 at the top. It keeps the lows and the pick attack whatever the gain.
 *   drive path   a high-pass at 500 Hz that keeps a quarter of the lows, then the other gang: an op-amp gain stage,
 *                0 to 36 dB, whose feedback cap closes the top (9 kHz at the bottom of Gain, 4 kHz at the top). The
 *                op-amps run on 18 V from a charge pump, so they swing +-8.5 V: they hardly ever clip themselves.
 *   clipping     germanium diodes to ground behind 1.5 k (solved exactly: os::DiodeClipper): soft, at about 0.3 V
 *   summing      clean + 2 x clipped: at low Gain mostly the clean guitar with a hairy, mid-forward edge; at high
 *                Gain the clipped part leads, with the clean underneath
 *   Treble       the active treble control: a high shelf at 1.2 kHz, -9 to +9 dB, then a fixed 11 kHz low-pass
 *   Output       compensated so that noon matches bypass at any Gain (LOUDNESS, measured on the test recording),
 *                -15 to +15 dB around that; up from there it is the big clean boost the original is loved for
 *
 * The drive path's op-amp limit and diodes run at 4x; the clean path is delayed to line up with them. */
#pragma once
#include "os/osfx.h"

struct Klone : os::Effect<Klone> {
    static constexpr os::Info info = os::Info{"Klone", os::Kind::Drive}.id("lib.klone").author("Open Stomp");
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.3f};
    os::Knob treble{"Treble", 0.0f, 1.0f, 0.5f};
    os::Knob output{"Output", 0.0f, 1.0f, 0.5f};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Output at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-7.05f, -10.84f, -13.85f, -15.90f, -17.34f};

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

    os::LowPass1 thin, opamp, top;
    Up4 up;
    Align align;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Biquad shelf;
    os::Smooth drive, clean, out;

    void init(os::Host &)
    {
        thin.set(500.0f, fs());
        top.set(11000.0f, fs());
        diodes.set(1.5e3f, os::diode::Ge, 9.0f);
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        thin.reset(); opamp.reset(); top.reset(); up.reset(); align.reset(); dc.reset(); shelf.reset();
        drive.reset(); clean.reset(); out.reset();
    }
    void knobs_changed()
    {
        drive.to(os::db_to_gain(36.0f * gain));
        clean.to(os::lin(gain, 1.0f, 0.4f));
        opamp.set(os::exp_map(gain, 9000.0f, 4000.0f), fs());
        shelf.high_shelf(1200.0f, os::lin(treble, -9.0f, 9.0f), fs());
        out.to(os::db_to_gain(os::lin(output, -15.0f, 15.0f) + os::table(LOUDNESS, gain)));
    }
    void block() { drive.glide(glide_k()); clean.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = x[i] - 0.75f * thin.tick(x[i]);          /* keeps a quarter of the lows */
            w[i] = opamp.tick(v * drive.at(frac(i)));
        }
        const os::DiodeClipper &d = diodes;
        up.run(w, n, [&d](float v) { return d.tick(8.5f * os::knee_clip(v * (1.0f / 8.5f), 0.9f)); });
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float sum = align.tick(x[i]) * clean.at(f) + 2.0f * dc.tick(w[i]);
            y[i] = top.tick(shelf.tick(sum)) * out.at(f);
        }
    }
};
OS_EFFECT(Klone)
