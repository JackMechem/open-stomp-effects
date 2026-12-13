/* Ratt2: the classic LM308 op-amp distortion of the 1980s (a Pro Co RAT 2), built from its circuit, for guitar and
 * bass alike. Volts throughout (1.0 = 1 V). It starts from the SDK's example effects/rodent.h (Open Stomp, GPL-3.0),
 * at well under half its cost: the IIR oversampler below instead of os::Oversample4, and a diode table only as wide
 * as the op-amp can swing.
 *
 *   gain stage   a non-inverting op-amp: gain 1 + Rdist / Z, where Z is two RC legs to ground (47 R + 2.2 uF, from
 *                1.5 kHz, and 560 R + 4.7 uF, from 60 Hz): each leg passes current above its corner, so the gain
 *                rises with frequency. That is why a bass's fundamental gets less of the gain than its growl, and
 *                the low end stays firm instead of farting out. 100 pF across Rdist, and the LM308's gain-bandwidth
 *                (about 1 MHz) shared out by the gain, close the top: at full Distortion the bandwidth is under
 *                500 Hz, the circuit's famous smooth roll-off
 *   the op-amp   slews at 0.3 V/us (the LM308's slow edges) and swings about +-4 V on 9 V
 *   clipping     1 k into two 1N914 silicon diodes to ground (solved exactly: os::DiodeClipper), hard at about 0.6 V
 *   Filter       the passive low-pass after the diodes: 1.5 k + the Filter pot (100 k, audio taper) into 3.3 nF:
 *                32 kHz at zero down to 475 Hz at full, so turning it up makes it darker, as on the original
 *   Volume       the output, compensated so that noon is about as loud as the block switched off at any Distortion
 *                (LOUDNESS: halfway between a bass recording and a guitar one), -15 to +15 dB around that
 *
 * The op-amp's slew and swing and the diodes run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Ratt2 : os::Effect<Ratt2> {
    static constexpr os::Info info = os::Info{"Ratt2", os::Kind::Drive}.id("lib.ratt2").author("Open Stomp");
    os::Knob distortion{"Distortion", 0.0f, 1.0f, 0.5f};
    os::Knob filter{"Filter", 0.0f, 1.0f, 0.4f};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};

    /* dB to add at Distortion 0, 1/4, 1/2, 3/4, 1 for Volume at noon to match bypass (at Filter's default):
     * halfway between a bass recording and a guitar one, which is quieter and so gets louder through it */
    static constexpr float LOUDNESS[5] = {-3.75f, -13.80f, -15.45f, -16.01f, -16.20f};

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

    os::LowPass1 leg1, leg2, feedback_cap, bandwidth, tone;    /* (legs: their high parts are the currents) */
    Up4 up;
    os::Slew slew;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Smooth rdist, out;

    void init(os::Host &)
    {
        leg1.set(os::rc_hz(47.0f, 2.2e-6f), fs());             /* 1.5 kHz */
        leg2.set(os::rc_hz(560.0f, 4.7e-6f), fs());            /* 60 Hz */
        slew.set(0.3f, 4.0f * fs());
        diodes.set(1000.0f, os::diode::Si, 4.0f);              /* (the op-amp never swings past 4 V) */
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        leg1.reset(); leg2.reset(); feedback_cap.reset(); bandwidth.reset(); tone.reset(); dc.reset();
        up.reset(); slew.reset(); rdist.reset(); out.reset();
    }
    void knobs_changed()
    {
        float r = 100.0f + 100e3f * os::taper_audio(distortion);   /* the pot, and a little left at zero */
        rdist.to(r);
        feedback_cap.set(os::clamp(os::rc_hz(r, 100e-12f), 20.0f, 0.45f * fs()), fs());
        bandwidth.set(os::clamp(1.0e6f / (1.0f + r / 47.0f), 20.0f, 0.45f * fs()), fs());
        tone.set(os::clamp(os::rc_hz(1500.0f + 100e3f * os::taper_audio(filter), 3.3e-9f), 20.0f, 0.45f * fs()), fs());
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS, distortion)));
    }
    void block() { rdist.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = x[i];
            float current = leg1.hp(v) * (1.0f / 47.0f) + leg2.hp(v) * (1.0f / 560.0f);   /* amps per volt */
            float boost = feedback_cap.tick(rdist.at(frac(i)) * current);
            w[i] = bandwidth.tick(v + boost);
        }
        os::Slew &s = slew;
        const os::DiodeClipper &d = diodes;
        up.run(w, n, [&s, &d](float v) { return d.tick(4.0f * os::sat(s.tick(v) * 0.25f)); });
        for (int i = 0; i < n; i++) y[i] = tone.tick(dc.tick(w[i])) * out.at(frac(i));
    }
};
OS_EFFECT(Ratt2)
