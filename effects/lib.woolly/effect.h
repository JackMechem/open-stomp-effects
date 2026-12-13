/* Woolly: a huge, wild bass fuzz (a Wooly Mammoth): two transistors coupled straight into each other, no low cut
 * anywhere, so the fuzz is as deep as the bass. Pinch starves the second transistor of current, from a fat, even
 * fuzz to a lopsided, sputtering, gated one. Volts throughout (1.0 = 1 V). Its stages:
 *
 *   input         the bass straight in: only a cap that passes everything above 10 Hz
 *   Wool          the first transistor's gain, set by how much its emitter is bypassed: 6 to 46 dB
 *   Q1            a transistor gain stage: it saturates softly on one swing and cuts off harder on the other;
 *                 its collector-base cap rolls it off above 6 kHz
 *   Pinch         where the second transistor sits on its curve (its bias). Pinch at zero: in the middle, so it
 *                 clips both swings about alike (fat, even). Turned up it slides toward cut-off: one swing clips
 *                 early, the waveform turns lopsided and thin, and at the top quiet parts fall below the point
 *                 where it conducts at all, so notes break up and sputter as they fade (a gate in the circuit)
 *   Q2            the transistor's curve (cut off below zero current, a soft ceiling at full current) at Pinch's
 *                 bias. Its coupling cap charges on hard notes and pushes the bias further toward cut-off for a
 *                 moment (about 40 ms), the sputter after a hard pick
 *   EQ            after a gentle roll-off at 7 kHz (the output stage), a passive filter: at zero a deep scoop in
 *                 the mids (-12 dB at 500 Hz) with the highs a little down (dark, all bass and fuzz); turned up the
 *                 scoop fills in and the highs come up (+8 dB from 2 kHz at full: bright and cutting). The lows
 *                 below the scoop stay as they are
 *   Output        the level, -15 to +15 dB: at noon about as loud as the block switched off, whatever Wool and Pinch
 *                 are (a table measured on a bass recording)
 *
 * The transistor stages run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Woolly : os::Effect<Woolly> {
    static constexpr os::Info info = os::Info{"Woolly", os::Kind::Drive}.id("lib.woolly").author("Open Stomp");
    os::Knob output{"Output", 0.0f, 1.0f, 0.5f};
    os::Knob wool{"Wool", 0.0f, 1.0f, 0.6f};
    os::Knob pinch{"Pinch", 0.0f, 1.0f, 0.3f};
    os::Knob eq{"EQ", 0.0f, 1.0f, 0.4f};

    /* dB to add at Wool 0, 1/4, 1/2, 3/4, 1 (a row per Pinch 0, 1/4, 1/2, 3/4, 1), so that Output at noon matches the
     * block switched off */
    static constexpr float LOUDNESS[5][5] = {{-4.63f, -8.38f, -9.68f, -10.11f, -10.28f},
                                             {-4.09f, -7.47f, -8.97f, -9.60f, -9.85f},
                                             {-0.07f, -5.32f, -7.56f, -8.53f, -8.93f},
                                             {7.65f, -2.07f, -5.42f, -6.85f, -7.43f},
                                             {12.00f, 4.05f, -1.72f, -3.88f, -4.78f}};
    static float table2(const float (&t)[5][5], float row, float col)
    {
        float r = os::clamp(row, 0.0f, 1.0f) * 4.0f;
        int i = (int)r;
        if (i > 3) i = 3;
        float a = os::table(t[i], col), b = os::table(t[i + 1], col);
        return a + (b - a) * (r - (float)i);
    }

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

    /* the two transistors at 4x */
    struct Fuzz {
        os::LowPass1 miller;                                   /* Q1's collector-base cap: its top end */
        os::LowPass1 charge;                                   /* Q2's coupling cap: the bias it pushes back */
        float gain = 1.0f, bias = 0.5f, rest = 0.0f;           /* (rest: Q2's output at its bias, taken off) */
        static float q2(float u)                               /* cut off below zero (a short, rounded turn-on), */
        {                                                      /* a soft ceiling at full current */
            if (u <= -0.1f) return 0.0f;
            if (u < 0.1f) return (u + 0.1f) * (u + 0.1f) * 2.5f;
            return os::sat(u);
        }
        float tick(float v)
        {
            float a = miller.tick(os::asym_clip(v * gain, 0.3f, 0.6f, 0.6f));   /* Q1: soft one way, harder the other */
            float b = bias - 0.5f * charge.y;                              /* (the cap pushes it toward cut-off) */
            float y = q2(1.5f * a + b) - rest;
            charge.tick(y > 0.0f ? y : 0.0f);
            return y;
        }
    };

    os::HighPass1 in_cap;
    Oversample up;
    Fuzz fz;
    os::DcBlock dc;
    os::LowPass1 fizz;
    os::Biquad scoop, top;
    os::Smooth out;

    void init(os::Host &)
    {
        in_cap.set(10.0f, fs());
        fz.miller.set(6000.0f, 4.0f * fs());
        fz.charge.set(4.0f, 4.0f * fs());                      /* (about 40 ms) */
        fizz.set(7000.0f, fs());
        dc.set(5.0f, fs());
    }
    void knobs_changed()
    {
        fz.gain = os::db_to_gain(os::lin(wool, 6.0f, 46.0f));
        fz.bias = os::lin(pinch, 0.6f, -0.75f);
        fz.rest = Fuzz::q2(fz.bias);
        scoop.peak(500.0f, 0.8f, os::lin(eq, -12.0f, 0.0f), fs());
        top.high_shelf(2000.0f, os::lin(eq, -4.0f, 8.0f), fs());
        out.to(os::db_to_gain(os::lin(output, -15.0f, 15.0f) + table2(LOUDNESS, pinch, wool)));
    }
    void block() { out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]);
        Fuzz &f = fz;
        up.run(w, n, [&f](float v) { return f.tick(v); });
        for (int i = 0; i < n; i++) y[i] = top.tick(scoop.tick(fizz.tick(dc.tick(w[i])))) * out.at(frac(i));
    }
};
OS_EFFECT(Woolly)
