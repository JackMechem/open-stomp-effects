/* Bender II: the three-transistor germanium fuzz of 1966 (a Tone Bender MkII): rawer, raspier and more cutting
 * than a two-transistor fuzz, with less bass and a sputter as notes die away. Volts throughout (1.0 = 1 V). Its
 * stages, as on the schematic:
 *
 *   Q1            a germanium transistor with its collector fed back to its base: about x6, clipping a little
 *                 and unevenly (a transistor saturates sharply on one swing and cuts off softly on the other)
 *   coupling      a small cap into Q2's low input impedance: the lows fall away below about 150 Hz, which keeps the
 *                 fuzz tight and mid-forward
 *   Attack        Q2's gain (the pot on its emitter): x2 to x30. Q2 clips softly and unevenly; germanium's slow
 *                 transistors round its top from about 6 kHz
 *   Q3            x5 more, clipping hard on one swing: the rasp. Germanium's leakage moves its bias with the
 *                 playing: a loud note pushes it toward cut-off (a follower of Q2's output, 2 ms in, 60 ms out),
 *                 so as a note dies it breaks up and sputters before it stops
 *   output        the output cap and the volume pot: the lows below 80 Hz cut, a gentle top roll-off at 7 kHz.
 *                 Volume at noon is about as loud as the block switched off, whatever Attack is (a table measured
 *                 on the test recording), -15 to +15 dB around that
 *
 * The transistors run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct BenderII : os::Effect<BenderII> {
    static constexpr os::Info info = os::Info{"Bender II", os::Kind::Drive}.id("lib.bender-ii").author("Open Stomp");
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob attack{"Attack", 0.0f, 1.0f, 0.7f};

    /* dB to add at Attack 0, 1/4, 1/2, 3/4, 1, so that Volume at noon matches the block switched off */
    static constexpr float LOUDNESS[5] = {-16.49f, -17.39f, -17.87f, -18.17f, -18.35f};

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

    /* the three transistors, at 4x */
    struct Transistors {
        os::LowPass1 ge_q2;                                    /* Q2's slow germanium: the top rounded */
        os::HighPass1 couple;                                  /* Q1 into Q2 */
        os::Envelope leak;                                     /* Q3's bias, moved by the playing */
        float tick(float v, float g2)
        {
            float a = os::asym_clip(6.0f * v, 0.6f, 0.3f, 0.8f);                     /* Q1 */
            float b = ge_q2.tick(os::asym_clip(g2 * couple.tick(a), 0.4f, 0.1f, 0.7f));   /* Q2 */
            float shift = 2.0f * leak.tick(b);
            return os::asym_clip(5.0f * b - shift, 0.3f, 0.0f, 0.55f);              /* Q3 */
        }
    };

    os::HighPass1 in_cap, out_cap;
    os::LowPass1 top;
    Oversample up;
    Transistors q;
    os::DcBlock dc;
    os::Smooth gain, out;

    void init(os::Host &)
    {
        float f4 = 4.0f * fs();
        in_cap.set(40.0f, fs());
        out_cap.set(80.0f, fs());
        top.set(7000.0f, fs());
        q.couple.set(150.0f, f4);
        q.ge_q2.set(6000.0f, f4);
        q.leak.set(2.0f, 120.0f, f4);
    }
    void knobs_changed()
    {
        gain.to(os::db_to_gain(os::lin(attack, 6.0f, 30.0f)));
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS, attack)));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]);
        Transistors &t = q;
        float g = gain.prev, dg = (gain.cur - gain.prev) / (float)(4 * n);   /* (Attack, ramped across the block) */
        up.run(w, n, [&t, &g, dg](float v) { g += dg; return t.tick(v, g); });
        for (int i = 0; i < n; i++) y[i] = top.tick(out_cap.tick(dc.tick(w[i]))) * out.at(frac(i));
    }
};
OS_EFFECT(BenderII)
