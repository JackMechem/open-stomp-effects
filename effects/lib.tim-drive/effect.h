/* Tim Drive: a transparent low-gain overdrive after the small boutique pedal famous for leaving a guitar's own
 * voice alone. One op-amp gain stage into silicon diodes to ground, with both tone controls as cuts: Bass trims
 * the lows before the clipping (tighter, clearer chords as it goes down), Treble trims the highs after it. Turned
 * up fully, neither does anything. Volts throughout (1.0 = 1 V).
 *
 *   gain stage   non-inverting: the guitar, plus (gain - 1) x what passes the Bass control, gain 0 to 34 dB. Bass
 *                is a pot in series with the gain leg's cap: the added part is high-passed at 40 Hz (Bass up) to
 *                800 Hz (Bass down). Its bandwidth closes from 14 to 7 kHz.
 *   the op-amp   swings about +-3.8 V on 9 V
 *   clipping     10 k into silicon diodes to ground, solved exactly (os::DiodeClipper), three ways (the switch):
 *                Sym, one diode each way (the most compressed); Asym, one up and two in series down (some even
 *                harmonics); Open, two each way (twice the headroom: the cleanest and loudest)
 *   Treble       a passive low-pass after the clipping, 20 kHz (up: no cut) down to 1.2 kHz
 *   Volume       compensated so that noon matches bypass at any Gain, in each clipping mode (LOUDNESS, measured on
 *                the test recording), -15 to +15 dB around that
 *
 * The op-amp's limit and the diodes run at 4x. A change of the clipping mode crossfades over one block. */
#pragma once
#include "os/osfx.h"

struct TimDrive : os::Effect<TimDrive> {
    static constexpr os::Info info = os::Info{"Tim Drive", os::Kind::Drive}.id("lib.tim-drive").author("Open Stomp");
    static constexpr const char *MODES[3] = {"Sym", "Asym", "Open"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.4f};
    os::Knob bass{"Bass", 0.0f, 1.0f, 0.6f};
    os::Knob treble{"Treble", 0.0f, 1.0f, 0.7f};
    os::Knob clipping{"Clipping", MODES, 3, 0};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Volume at noon to match bypass, per clipping mode */
    static constexpr float LOUDNESS[3][5] = {
        {0.26f, -7.01f, -11.92f, -14.51f, -15.86f},
        {0.23f, -7.52f, -13.74f, -17.36f, -19.12f},
        {0.20f, -7.93f, -15.01f, -19.32f, -21.39f},
    };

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
    os::LowPass1 leg, bandwidth, cut;
    Up4 up;
    os::DiodeClipper diodes[3];
    os::DcBlock dc;
    os::Smooth boost, out;
    int mode = 0, was = 0;                                     /* the clipping now, and in the last block */

    void init(os::Host &)
    {
        input.set(30.0f, fs());
        const os::Diode si = os::diode::Si, si2{si.is, 2.0f * si.n};   /* (two in series: twice the voltage) */
        diodes[0].set(10e3f, si, si, 4.0f);
        diodes[1].set(10e3f, si, si2, 4.0f);
        diodes[2].set(10e3f, si2, si2, 4.0f);
    }
    void reset()                                               /* (switched on again: all but the diode tables) */
    {
        input.reset(); leg.reset(); bandwidth.reset(); cut.reset(); up.reset(); dc.reset(); boost.reset(); out.reset();
        was = mode;
    }
    void knobs_changed()
    {
        mode = clipping.index();
        boost.to(os::db_to_gain(34.0f * gain) - 1.0f);
        leg.set(os::exp_map(bass, 800.0f, 40.0f), fs());
        bandwidth.set(os::exp_map(gain, 14000.0f, 7000.0f), fs());
        cut.set(os::exp_map(treble, 1200.0f, 20000.0f), fs());
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS[mode], gain)));
    }
    void block() { boost.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = input.tick(x[i]);
            w[i] = bandwidth.tick(v + boost.at(frac(i)) * leg.hp(v));
        }
        const os::DiodeClipper &d = diodes[mode];
        if (was == mode) {
            up.run(w, n, [&d](float v) { return d.tick(3.8f * os::knee_clip(v * (1.0f / 3.8f), 0.85f)); });
        } else {                                               /* a new mode: crossfade from the old one */
            const os::DiodeClipper &o = diodes[was];
            float t = 0.0f;
            const float dt = 1.0f / (float)(4 * n);
            up.run(w, n, [&d, &o, &t, dt](float v) {
                v = 3.8f * os::knee_clip(v * (1.0f / 3.8f), 0.85f);
                t += dt;
                float a = o.tick(v);
                return a + (d.tick(v) - a) * t;
            });
            was = mode;
        }
        for (int i = 0; i < n; i++) y[i] = cut.tick(dc.tick(w[i])) * out.at(frac(i));
    }
};
OS_EFFECT(TimDrive)
