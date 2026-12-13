/* Duality: two bass fuzzes side by side (a Darkglass Duality Fuzz), blended into each other, with the clean bass
 * mixed in under them. Volts throughout (1.0 = 1 V). The two circuits share the input and the Fuzz knob:
 *
 *   A, tight      the lows taken out first (an RC high-pass at 200 Hz), so a low B doesn't flub; a high-gain
 *                 stage (20 to 56 dB) into a hard-kneed clip, and a gate in front of it: below about -40 dBFS at
 *                 the input it passes nothing, so notes stop dead and the fuzz spits as they fade. Then its
 *                 collector cap at 6 kHz: buzzy, tight, precise
 *   B, big        everything from 15 Hz; two soft-clipping stages in a row (0 to 30 dB into the first, x10 into
 *                 the second), each with a cap that rounds the edges (3 kHz, then 2.2 kHz): a huge, smooth,
 *                 woolly fuzz with all the lows
 *   Blend         A against B. Each is levelled to match the clean bass (a table over Fuzz each, measured on a
 *                 bass recording), so Blend crossfades sides about as loud as each other; at noon each gets a
 *                 little more than half, as the two only partly line up
 *   Fuzz          the gain into both
 *   Focus         Off or On: On pushes the fuzz's mids, +6 dB at 700 Hz (and a little less level to match), so it
 *                 cuts through a band
 *   Tone          a low-pass on the fuzz, 800 Hz to 10 kHz: from dark and thick to open and fizzy
 *   Dry           the clean bass mixed back in, 0 to 100 %: at 0 % the fuzz alone. The clean side carries the
 *                 attack and the fundamental under the fuzz
 *   Level         the output, -15 to +15 dB: at noon about as loud as the block switched off, whatever Fuzz, Blend
 *                 and Dry are
 *
 * Both circuits run at 4x, on one oversampler (IIR half-band filters, below), and are mixed there. */
#pragma once
#include "os/osfx.h"

struct Duality : os::Effect<Duality> {
    static constexpr os::Info info = os::Info{"Duality", os::Kind::Drive}.id("lib.duality").author("Open Stomp");
    static constexpr const char *FOCUS[2] = {"Off", "On"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob fuzz{"Fuzz", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob dry{"Dry", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob focus{"Focus", FOCUS, 2, 0};

    /* dB to add to each side at Fuzz 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean bass */
    static constexpr float LOUD_A[5] = {-10.16f, -13.71f, -15.39f, -16.17f, -16.53f};
    static constexpr float LOUD_B[5] = {-13.59f, -15.51f, -16.34f, -16.62f, -16.73f};

    /* ---- 4x oversampling: two 2x steps, each a pair of all-pass chains (a polyphase IIR half-band filter: the
     * classic elliptic design, as in Laurent de Soras' HIIR; coefficients worked out for these two steps).
     * 48 -> 96 kHz: 6 all-passes, flat to 20 kHz, -75 dB from 28 kHz; 96 -> 192 kHz: 3, -64 dB from 76 kHz. Its
     * phase isn't linear, which a fuzz doesn't mind, and it costs a fraction of a long FIR. */
    template <int N> struct Allpasses {                        /* first-order all-passes in z^-2, alternating paths */
        float s[N + 2] = {};                                   /* s[i]: section i's last input (= i - 2's output) */
        float path(const float *c, float x, int p)
        {
            int i = p;
            for (; i < N; i += 2) { float y = c[i] * (x - s[i + 2]) + s[i]; s[i] = x; x = y; }
            s[i] = x;                                          /* (the path's last output) */
            return x;
        }
        void up(const float *c, float x, float &a, float &b) { a = path(c, x, 0); b = path(c, x, 1); }
        float down(const float *c, float early, float late) { return 0.5f * (path(c, late, 0) + path(c, early, 1)); }
    };
    struct Oversample {
        static constexpr float C1[6] = {0.066691630f, 0.235677025f, 0.441964767f, 0.634402038f, 0.795088604f, 0.932599892f};
        static constexpr float C2[3] = {0.100660052f, 0.364796481f, 0.746955542f};
        Allpasses<6> u1, d1;
        Allpasses<3> u2, d2;
        template <class F> void run(float *w, int n, F f)
        {
            for (int i = 0; i < n; i++) {
                float a, b, p0, p1, p2, p3;
                u1.up(C1, w[i], a, b);
                u2.up(C2, a, p0, p1);
                u2.up(C2, b, p2, p3);
                p0 = f(p0); p1 = f(p1); p2 = f(p2); p3 = f(p3);
                float e = d2.down(C2, p0, p1);                /* (in this order: one filter, in time) */
                float l = d2.down(C2, p2, p3);
                w[i] = d1.down(C1, e, l);
            }
        }
    };

    /* the two circuits at 4x */
    struct Circuits {
        os::HighPass1 tight;                                   /* A: the lows out before it clips */
        os::LowPass1 cap_a, cap_b1, cap_b2;
        float ga = 1.0f, gb = 1.0f;                            /* the gains into A and B */
        float wa = 0.0f, wb = 0.0f, da = 0.0f, db = 0.0f;      /* their shares (levelled), ramped per 4x sample */
        static constexpr float GATE = 0.01f;                   /* A's gate: about -40 dBFS */
        float tick(float v)
        {
            float t = tight.tick(v);
            float m = os::abs(t) - GATE;                       /* the gate: a dead zone with a rounded edge */
            m = m > 0.0f ? m * m / (m + GATE) : 0.0f;
            float a = cap_a.tick(os::knee_clip(os::clamp((t < 0.0f ? -m : m) * ga, -4.0f, 4.0f), 0.6f));
            float b1 = cap_b1.tick(os::sat(v * gb));
            float b = cap_b2.tick(os::sat(10.0f * b1 + 0.1f));
            wa += da; wb += db;
            return wa * a + wb * b;
        }
    };

    os::HighPass1 in_cap;
    Oversample up;
    Circuits fz;
    os::DcBlock dc;
    os::Biquad push, lp;
    os::Smooth wa, wb, out;

    void init(os::Host &)
    {
        float f4 = 4.0f * fs();
        in_cap.set(15.0f, fs());
        fz.tight.set(200.0f, f4);
        fz.cap_a.set(6000.0f, f4); fz.cap_b1.set(3000.0f, f4); fz.cap_b2.set(2200.0f, f4);
        dc.set(5.0f, fs());
    }
    void knobs_changed()
    {
        bool on = focus.index() == 1;
        if (on) push.peak(700.0f, 0.8f, 6.0f, fs()); else push.flat();
        lp.lowpass(os::exp_map(tone, 800.0f, 10000.0f), 0.6f, fs());
        fz.ga = os::db_to_gain(os::lin(fuzz, 20.0f, 56.0f));
        fz.gb = os::db_to_gain(os::lin(fuzz, 0.0f, 30.0f));
        float trim = on ? -2.0f : 0.0f;
        float b = blend, sa = (1.0f - b) * (1.0f + 0.375f * b), sb = b * (1.0f + 0.375f * (1.0f - b));
        wa.to(os::db_to_gain(os::table(LOUD_A, fuzz) + trim) * sa);   /* (each 0.59 at noon: the two only partly */
        wb.to(os::db_to_gain(os::table(LOUD_B, fuzz) + trim) * sb);   /* line up, so the middle needs a little more) */
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block()
    {
        wa.glide(glide_k()); wb.glide(glide_k()); out.glide(glide_k());
        float step = 1.0f / (4.0f * (float)n());               /* (the shares ramp across the block at 4x) */
        fz.wa = wa.prev; fz.wb = wb.prev;
        fz.da = (wa.cur - wa.prev) * step; fz.db = (wb.cur - wb.prev) * step;
    }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]);
        Circuits &c = fz;
        up.run(w, n, [&c](float v) { return c.tick(v); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), d = ramp(dry, i);
            float v = lp.tick(push.tick(dc.tick(w[i])));
            y[i] = (v + (x[i] - v) * d) * out.at(f);
        }
    }
};
OS_EFFECT(Duality)
