/* Octavio: the octave-up fuzz of the late 1960s (an Octavia): a fuzz whose signal is folded over, so that each note
 * rings an octave higher, ring-modulator-like and buzzing, best on single notes high on the neck. Volts throughout
 * (1.0 = 1 V). Its stages, as on the schematic:
 *
 *   Fuzz        the input transistor stage's drive: x2 to x40 into a soft, even clip
 *   transformer an audio transformer splits the signal into two opposite halves; it passes 120 Hz to 4 kHz
 *   rectifier   two germanium diodes, one on each half, joined: the signal's absolute value (full-wave
 *               rectified), so each cycle becomes two and the note sounds an octave up. Their soft knee rounds the
 *               folds, and the halves aren't quite equal (a fifth of the unfolded signal comes through): a little of
 *               the note itself stays under the octave
 *   output      the rectifier's DC and its slow swell with each pick removed (a 100 Hz high-pass, two poles), then
 *               a second transistor stage, x3 into a soft clip, and the top softened from 6 kHz. Volume at noon
 *               is about as loud as the block switched off, whatever Fuzz is (a table measured on the test
 *               recording), -15 to +15 dB around that
 *
 * The clipping stages and the rectifier run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Octavio : os::Effect<Octavio> {
    static constexpr os::Info info = os::Info{"Octavio", os::Kind::Drive}.id("lib.octavio").author("Open Stomp");
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob fuzz{"Fuzz", 0.0f, 1.0f, 0.6f};

    /* dB to add at Fuzz 0, 1/4, 1/2, 3/4, 1, so that Volume at noon matches the block switched off */
    static constexpr float LOUDNESS[5] = {-11.49f, -16.59f, -19.22f, -19.92f, -19.65f};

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

    /* the input stage, the transformer, the rectifier and the output stage, at 4x */
    struct Circuit {
        os::HighPass1 lows;                                    /* the transformer's band */
        os::LowPass1 highs;
        os::HighPass1 thump1, thump2;                          /* the rectifier's DC and swell out */
        float gain = 1.0f;
        float tick(float v)
        {
            float a = os::sat(gain * v);                                   /* the input stage */
            float t = highs.tick(lows.tick(a));                            /* the transformer */
            float folded = os::sqrt(t * t + 0.01f) - 0.1f;                 /* |t|, its knee rounded (the diodes) */
            float r = 2.0f * folded + 0.2f * t;                            /* (and the halves' imbalance) */
            return os::sat(3.0f * thump2.tick(thump1.tick(r)));            /* the output stage */
        }
    };

    os::HighPass1 in_cap;
    os::DcBlock dc;                                            /* (what the output stage's clip leaves) */
    os::LowPass1 top;
    Oversample up;
    Circuit c;
    os::Smooth gain, out;

    void init(os::Host &)
    {
        float f4 = 4.0f * fs();
        in_cap.set(60.0f, fs());
        c.lows.set(120.0f, f4);
        c.highs.set(4000.0f, f4);
        c.thump1.set(100.0f, f4);
        c.thump2.set(100.0f, f4);
        top.set(6000.0f, fs());
    }
    void knobs_changed()
    {
        gain.to(os::db_to_gain(os::lin(fuzz, 6.0f, 32.0f)));
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS, fuzz)));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]);
        Circuit &k = c;
        float dg = (gain.cur - gain.prev) / (float)(4 * n);       /* (Fuzz, ramped across the block) */
        k.gain = gain.prev;
        up.run(w, n, [&k, dg](float v) { k.gain += dg; return k.tick(v); });
        for (int i = 0; i < n; i++) y[i] = top.tick(dc.tick(w[i])) * out.at(frac(i));
    }
};
OS_EFFECT(Octavio)
