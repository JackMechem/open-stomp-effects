/* EB Drive: a bass overdrive built around a simulated preamp tube (an EBS MultiDrive), with three modes: the lows
 * kept clean under the drive, the full range driven, or a second tube stage for more compression. Volts throughout
 * (1.0 = 1 V).
 *
 *   split       Std and Tubesim: a crossover at 200 Hz (Linkwitz-Riley, 24 dB an octave: the two halves sum back
 *               to the bass with its level flat). The lows go round the drive untouched: the fundamental and the
 *               punch stay clean at any Drive, and only the bass's harmonics are driven. Flat: no split, the whole
 *               bass (from 35 Hz) into the drive, which then compresses the lows too: a looser, fuzzier sound
 *   Drive       the gain into the tube stage, 0 dB (clean, as on the original) to 60 dB
 *   tube        a triode-like stage: a soft, smooth curve with its bias off centre, so it clips the two halves of
 *               the wave differently and adds even harmonics, at about 2 V
 *   Tubesim     a second tube stage after the first, as the original's Tubesim mode: more harmonics, more
 *               compression and a little less top (a gentle low-pass from 5 kHz after the Tone)
 *   Tone        the drive's top end: a low-pass from 1.5 kHz to 12 kHz (noon 4.2 kHz). The original has no tone
 *               control (its drive runs to about 12 kHz); this one tames the fizz on a bright bass
 *   levelling   the drive side is levelled (a table per mode over Drive, measured on a bass recording): at Drive 0
 *               it passes as it is (the block is then all but transparent); from a quarter up it sits 5 dB under the
 *               whole bass (Std, Tubesim: the clean lows make up the rest), or matches it (Flat)
 *   Volume      the output, -15 to +15 dB; at noon about as loud as the block switched off, in any mode
 *
 * The tube stages run at 4x, with IIR half-band filters (below). The modes crossfade over a few milliseconds. */
#pragma once
#include "os/osfx.h"

struct EbDrive : os::Effect<EbDrive> {
    static constexpr os::Info info = os::Info{"EB Drive", os::Kind::Drive}.id("lib.eb-drive").author("Open Stomp");
    static constexpr const char *MODE[3] = {"Tubesim", "Std", "Flat"};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.45f};
    os::Knob mode{"Mode", MODE, 3, 1};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};

    /* dB to add to the drive side at Drive 0, 1/4, 1/2, 3/4, 1, per mode (Tubesim, Std, Flat) */
    static constexpr float LOUDNESS[3][5] = {{0.00f, -13.22f, -23.37f, -27.29f, -27.96f},
                                             {0.00f, -10.71f, -22.70f, -28.12f, -29.22f},
                                             {0.00f, -12.72f, -21.32f, -23.71f, -24.08f}};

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

    os::Biquad lp1, lp2, hp1, hp2, top;                       /* (the crossover: Linkwitz-Riley) */
    os::HighPass1 in_cap;
    os::LowPass1 softer;
    Up4 up;
    Align align;
    os::DcBlock dc;
    os::Smooth gain, wet, out, lows, second;
    float off1 = 0.0f, off2 = 0.0f;                            /* the tube stages' offsets at rest */

    void init(os::Host &)
    {
        lp1.lowpass(200.0f, 0.70710678f, fs()); lp2 = lp1;
        hp1.highpass(200.0f, 0.70710678f, fs()); hp2 = hp1;
        in_cap.set(35.0f, fs());
        softer.set(5000.0f, fs());
        off1 = os::sat(0.2f);
        off2 = os::sat(-0.25f);
    }
    void knobs_changed()
    {
        int m = mode.index();
        gain.to(os::db_to_gain(60.0f * drive));
        float t[5];
        for (int i = 0; i < 5; i++) t[i] = LOUDNESS[m][i];
        wet.to(os::db_to_gain(os::table(t, drive)));
        lows.to(m == 2 ? 0.0f : 1.0f);
        second.to(m == 0 ? 1.0f : 0.0f);
        top.lowpass(os::exp_map(tone, 1500.0f, 12000.0f), 0.70710678f, fs());
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f)));
    }
    void block()
    {
        float k = glide_k();
        gain.glide(k); wet.glide(k); out.glide(k);
        lows.glide(0.3f); second.glide(0.3f);                  /* (a switch: a few blocks' crossfade) */
    }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK], lo[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float f = frac(i), v = x[i], k = lows.at(f);
            float l = lp2.tick(lp1.tick(v)), h = hp2.tick(hp1.tick(v)), full = in_cap.tick(v);
            lo[i] = l * k;
            w[i] = (full + (h - full) * k) * gain.at(f);         /* Std: the bass above 200 Hz; Flat: all of it */
        }
        /* the tube stages: 2 V of headroom, biased off centre (each with its offset taken off again); the second
         * crossfaded in by Tubesim, and left out once it has faded away */
        const float t2 = second.at(1.0f), o1 = off1, o2 = off2;
        if (t2 < 1e-4f)
            up.run(w, n, [o1](float v) { return 2.0f * (os::sat(v * 0.5f + 0.2f) - o1); });
        else
            up.run(w, n, [t2, o1, o2](float v) {
                float a = 2.0f * (os::sat(v * 0.5f + 0.2f) - o1);
                float b = 2.0f * (os::sat(a * 0.75f - 0.25f) - o2);
                return a + (b - a) * t2;
            });
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float d = top.tick(dc.tick(w[i])), t = second.at(f);
            d = (d + (softer.tick(d) - d) * t) * wet.at(f);      /* (Tubesim: a little less top) */
            float m = align.tick(lo[i]) + d;
            y[i] = m * out.at(f);
        }
    }
};
OS_EFFECT(EbDrive)
