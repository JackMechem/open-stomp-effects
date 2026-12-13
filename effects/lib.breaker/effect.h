/* Breaker: a low-gain, open overdrive after the early-90s British "blues" pedal that started a family of
 * transparent drives. One op-amp stage with two silicon diodes in series each way in its feedback: the diodes
 * limit only what the stage adds above the clean guitar, so the clean signal is always there under the grit. That
 * and the high (1.1 V) clipping point keep it dynamic: soft picking is nearly clean, digging in breaks up. Volts
 * throughout (1.0 = 1 V).
 *
 *   gain stage   non-inverting: the guitar, plus (gain - 1) x its highs above 160 Hz (a cap in the gain leg), gain
 *                0 to 30 dB; its bandwidth closes from 10 to 5 kHz
 *   clipping     the added part only, limited softly to +-1.1 V (two diodes in series each way); the clean guitar
 *                is added back after it, delayed to line up with the 4x path
 *   voicing      a broad +3 dB rise at 800 Hz (the mid-forward voice), then Tone: a high shelf at 2 kHz, -12 to
 *                +6 dB, and a fixed 9 kHz low-pass
 *   Volume       compensated so that noon matches bypass at any Gain (LOUDNESS, measured on the test recording),
 *                -15 to +15 dB around that
 *
 * The clipping runs at 4x. */
#pragma once
#include "os/osfx.h"

struct Breaker : os::Effect<Breaker> {
    static constexpr os::Info info = os::Info{"Breaker", os::Kind::Drive}.id("lib.breaker").author("Open Stomp");
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.5f};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Volume at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-1.22f, -8.32f, -15.15f, -20.31f, -23.16f};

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

    os::HighPass1 input;
    os::LowPass1 leg, bandwidth, top;
    Up4 up;
    Align align;
    os::DcBlock dc;
    os::Biquad mids, shelf;
    os::Smooth boost, out;

    void init(os::Host &)
    {
        input.set(30.0f, fs());
        leg.set(160.0f, fs());
        top.set(9000.0f, fs());
        mids.peak(800.0f, 0.6f, 3.0f, fs());
    }
    void reset()
    {
        input.reset(); leg.reset(); bandwidth.reset(); top.reset(); up.reset(); align.reset(); dc.reset();
        mids.reset(); shelf.reset(); boost.reset(); out.reset();
    }
    void knobs_changed()
    {
        boost.to(os::db_to_gain(30.0f * gain) - 1.0f);
        bandwidth.set(os::exp_map(gain, 10000.0f, 5000.0f), fs());
        shelf.high_shelf(2000.0f, os::lin(tone, -12.0f, 6.0f), fs());
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS, gain)));
    }
    void block() { boost.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK], c[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            c[i] = input.tick(x[i]);
            w[i] = bandwidth.tick(boost.at(frac(i)) * leg.hp(c[i]));
        }
        up.run(w, n, [](float v) { return 1.1f * os::sat(v * (1.0f / 1.1f)); });
        for (int i = 0; i < n; i++) {
            float v = align.tick(c[i]) + dc.tick(w[i]);
            y[i] = top.tick(shelf.tick(mids.tick(v))) * out.at(frac(i));
        }
    }
};
OS_EFFECT(Breaker)
