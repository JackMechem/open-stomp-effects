/* Dist Plus: the classic two-knob distortion of the late 1970s, an op-amp gain stage into germanium diodes, written
 * from its circuit. Volts throughout (1.0 = 1 V).
 *
 *   gain stage   a 741 op-amp, non-inverting: gain 1 + 1 M / Z, where Z is the Distortion pot (1 M, reverse audio
 *                taper) plus 4.7 k in series with 47 nF to ground. The cap passes current only above
 *                1 / (2 pi R 47 nF), so the lows get less gain: at full Distortion the gain is 214 above 720 Hz and
 *                falls toward 1 below it. The 741's gain-bandwidth (1 MHz) shared out by the gain closes the top
 *                (4.7 kHz at full): the bright, thin bite of the original.
 *   the op-amp   swings about +-3.5 V on 9 V
 *   clipping     10 k into two germanium diodes to ground (solved exactly: os::DiodeClipper), with 1 nF across
 *                them (a 16 kHz low-pass): soft, early clipping at about 0.3 V
 *   output       the Output pot, compensated so that noon matches bypass at any Distortion (LOUDNESS, measured on
 *                the test recording), -15 to +15 dB around that
 *
 * The op-amp's limit and the diodes run at 4x. */
#pragma once
#include "os/osfx.h"

struct DistPlus : os::Effect<DistPlus> {
    static constexpr os::Info info = os::Info{"Dist Plus", os::Kind::Drive}.id("lib.dist-plus").author("Open Stomp");
    os::Knob output{"Output", 0.0f, 1.0f, 0.5f};
    os::Knob distortion{"Distortion", 0.0f, 1.0f, 0.5f};

    /* dB to add at Distortion 0, 1/4, 1/2, 3/4, 1 for Output at noon to match bypass */
    static constexpr float LOUDNESS[5] = {1.27f, -2.11f, -5.39f, -7.84f, -9.05f};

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

    os::LowPass1 leg, bandwidth, cap;                          /* leg: its high part is the current to ground */
    Up4 up;
    os::DiodeClipper diodes;
    os::DcBlock dc;
    os::Smooth boost, out;

    void init(os::Host &)
    {
        diodes.set(10e3f, os::diode::Ge, 4.0f);
        cap.set(os::rc_hz(10e3f, 1e-9f), fs());                /* 16 kHz */
    }
    void reset()                                               /* (switched on again: all but the diode table) */
    {
        leg.reset(); bandwidth.reset(); cap.reset(); dc.reset(); up.reset(); boost.reset(); out.reset();
    }
    void knobs_changed()
    {
        float r = 4.7e3f + 1e6f * os::taper_audio(1.0f - distortion);   /* reverse audio: down as the knob goes up */
        float gain = 1.0f + 1e6f / r;
        boost.to(1e6f / r);
        leg.set(os::clamp(os::rc_hz(r, 47e-9f), 1.0f, 0.45f * fs()), fs());
        bandwidth.set(os::clamp(1.0e6f / gain, 20.0f, 0.45f * fs()), fs());
        out.to(os::db_to_gain(os::lin(output, -15.0f, 15.0f) + os::table(LOUDNESS, distortion)));
    }
    void block() { boost.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float v = x[i];
            w[i] = bandwidth.tick(v + boost.at(frac(i)) * leg.hp(v));
        }
        const os::DiodeClipper &d = diodes;
        up.run(w, n, [&d](float v) { return d.tick(3.5f * os::knee_clip(v * (1.0f / 3.5f), 0.8f)); });
        for (int i = 0; i < n; i++) y[i] = dc.tick(cap.tick(w[i])) * out.at(frac(i));
    }
};
OS_EFFECT(DistPlus)
