/* OC Drive: an amp-like overdrive after the well-known American pedal that clips with MOSFETs: from a fat, slightly
 * compressed crunch to the roar of a cranked British stack, with a full low end. Volts throughout (1.0 = 1 V).
 *
 *   gain stage   an op-amp, non-inverting: the guitar, plus (gain - 1) x its highs above 300 Hz (the gain leg's
 *                cap), gain 6 to 44 dB on Drive; its bandwidth closes from 14 to 5 kHz
 *   the op-amp   swings about +-3.8 V on 9 V
 *   clipping     2.2 k into two MOSFETs wired as diodes, to ground: they conduct from about 1 V and bend much more
 *                gently than silicon diodes (modelled as diodes with a high ideality, solved exactly:
 *                os::DiodeClipper), so the drive stays open and a little loose
 *   HP / LP      the switch. LP: the guitar's highs are rounded at 3 kHz before the clipping: smoother, darker,
 *                more compressed. HP: no rounding, 4 dB more drive and a +3 dB rise at 1 kHz after it: brighter,
 *                more mids, more bite. The two crossfade as the switch moves.
 *   Tone         a passive low-pass, 1 kHz to 12 kHz, then a fixed 9 kHz low-pass
 *   Volume       compensated so that noon matches bypass at any Drive, in either mode (LOUDNESS, measured on the
 *                test recording), -15 to +15 dB around that
 *
 * The op-amp's limit and the MOSFETs run at 4x. */
#pragma once
#include "os/osfx.h"

struct OcDrive : os::Effect<OcDrive> {
    static constexpr os::Info info = os::Info{"OC Drive", os::Kind::Drive}.id("lib.oc-drive").author("Open Stomp");
    static constexpr const char *MODES[2] = {"HP", "LP"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob mode{"Mode", MODES, 2, 0};

    /* dB to add at Drive 0, 1/4, 1/2, 3/4, 1 for Volume at noon to match bypass, per mode */
    static constexpr float LOUDNESS[2][5] = {
        {-10.35f, -18.34f, -22.91f, -24.68f, -25.21f},
        {-3.86f, -12.79f, -19.30f, -22.25f, -23.21f},
    };
    static constexpr os::Diode MOSFET{1.0e-9f, 3.5f};         /* ~1.25 V at 1 mA, a soft bend */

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
    os::LowPass1 leg, bandwidth, round, cut, top;
    Up4 up;
    os::DiodeClipper fets;
    os::DcBlock dc;
    os::Biquad mid;                                            /* (band-pass, 0 dB at 1 kHz: added for the rise) */
    os::Smooth boost, hp, out;                                 /* hp: 1 in HP mode, 0 in LP, gliding between */

    void init(os::Host &)
    {
        input.set(30.0f, fs());
        leg.set(300.0f, fs());
        round.set(3000.0f, fs());
        top.set(9000.0f, fs());
        mid.bandpass(1000.0f, 0.8f, fs());
        fets.set(2.2e3f, MOSFET, 4.0f);
    }
    void reset()                                               /* (switched on again: all but the table) */
    {
        input.reset(); leg.reset(); bandwidth.reset(); round.reset(); cut.reset(); top.reset(); up.reset();
        dc.reset(); mid.reset(); boost.reset(); hp.reset(); out.reset();
    }
    void knobs_changed()
    {
        int m = mode.index();
        boost.to(os::db_to_gain(os::lin(drive, 6.0f, 44.0f)) - 1.0f);
        hp.to(m == 0 ? 1.0f : 0.0f);
        bandwidth.set(os::exp_map(drive, 14000.0f, 5000.0f), fs());
        cut.set(os::exp_map(tone, 1000.0f, 12000.0f), fs());
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS[m], drive)));
    }
    void block() { boost.glide(glide_k()); hp.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float f = frac(i), h = hp.at(f);
            float v = input.tick(x[i]);
            v = bandwidth.tick(v + boost.at(f) * leg.hp(v));
            float r = round.tick(v);
            w[i] = (r + (v - r) * h) * (1.0f + 0.585f * h);    /* HP: unrounded, +4 dB */
        }
        const os::DiodeClipper &d = fets;
        up.run(w, n, [&d](float v) { return d.tick(3.8f * os::knee_clip(v * (1.0f / 3.8f), 0.85f)); });
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float v = dc.tick(w[i]);
            v += 0.413f * hp.at(f) * mid.tick(v);              /* +3 dB at 1 kHz in HP */
            y[i] = top.tick(cut.tick(v)) * out.at(f);
        }
    }
};
OS_EFFECT(OcDrive)
