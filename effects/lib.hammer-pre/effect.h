/* Hammer Pre: a bass preamp (an Aguilar Tone Hammer): a clean-to-gritty gain stage and a three-band EQ with a
 * sweepable mid, to shape the bass before an amp or as a DI. Volts throughout (1.0 = 1 V).
 *
 *   gain stage   0 to 30 dB into a soft, smooth saturating stage that flattens out at 1 V: nearly clean at the
 *                bottom of Gain, warm and thicker by noon, a gritty growl at the top
 *   low end      as Gain rises the stage's lows are held back first (up to 12 dB below 150 Hz, a shelf) and put
 *                back after it (the same shelf the other way): the fundamental stays clean and round while the
 *                mids and the attack take the grit, so the low end doesn't flub out at high Gain
 *   Bass         -18 to +18 dB, a shelf at 80 Hz (all of it at 40 Hz and below)
 *   Mid          -17 to +17 dB, a broad peak (Q 0.9) at Mid Freq
 *   Mid Freq     180 Hz to 1 kHz
 *   Treble       -18 to +18 dB, a shelf at 4 kHz
 *   Master       the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off at
 *                any Gain (LOUDNESS, measured on a bass recording)
 *
 * The saturation runs at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct HammerPre : os::Effect<HammerPre> {
    static constexpr os::Info info = os::Info{"Hammer Pre", os::Kind::Drive}.id("lib.hammer-pre").author("Open Stomp");
    os::Knob master{"Master", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.3f};
    os::Knob treble{"Treble", -18.0f, 18.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -17.0f, 17.0f, 0.0f, os::Unit::dB};
    os::Knob mid_freq{"Mid Freq", 180.0f, 1000.0f, 450.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob bass{"Bass", -18.0f, 18.0f, 0.0f, os::Unit::dB};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Master at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-3.09f, -9.94f, -15.72f, -20.13f, -23.26f};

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

    os::Biquad hold, restore, eq_bass, eq_mid, eq_treble;
    Up4 up;
    os::DcBlock dc;
    os::Smooth drive, out;
    float off = 0.0f;                                          /* the stage's offset at rest */

    void init(os::Host &) { off = os::sat(0.1f); }
    void knobs_changed()
    {
        float held = 12.0f * gain;
        hold.low_shelf(150.0f, -held, fs());
        restore.low_shelf(150.0f, held, fs());
        drive.to(os::db_to_gain(30.0f * gain));
        eq_bass.low_shelf(80.0f, bass, fs());
        eq_mid.peak(mid_freq, 0.9f, mid, fs());
        eq_treble.high_shelf(4000.0f, treble, fs());
        out.to(os::db_to_gain(os::lin(master, -15.0f, 15.0f) + os::table(LOUDNESS, gain)));
    }
    void block() { drive.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = hold.tick(x[i]) * drive.at(frac(i));
        /* the stage: flat out at 1 V (from 2 V in), a touch lopsided (its bias a little off centre, the offset taken off) */
        const float o = off;
        up.run(w, n, [o](float v) { return os::sat(v * 1.5f + 0.1f) - o; });
        for (int i = 0; i < n; i++) {
            float v = restore.tick(dc.tick(w[i]));
            y[i] = eq_treble.tick(eq_mid.tick(eq_bass.tick(v))) * out.at(frac(i));
        }
    }
};
OS_EFFECT(HammerPre)
