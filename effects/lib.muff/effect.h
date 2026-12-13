/* Muff: the classic four-transistor fuzz of the 1970s (a Big Muff Pi), a thick, sustaining wall of fuzz with its
 * scooped mids. Volts throughout (1.0 = 1 V). Its stages, as on the schematic:
 *
 *   input stage   a transistor booster (Q1): the lows below about 50 Hz cut by its input cap, about x5 of gain
 *   Sustain       a pot into the first clipping stage: -40 dB at zero to +6 dB at full, on an audio taper
 *   two clipping  Q2 and Q3, each a common-emitter stage with a pair of silicon diodes in its feedback: gain about
 *   stages        x20 until the diodes conduct, then they hold the output near +-0.6 V (a soft clip, a little
 *                 lopsided as the transistor's own bias is). The 500 pF across each stage's 100 k feedback resistor
 *                 shunts it above about 3.2 kHz, which rounds the clipped edges: why a Muff is thick, not fizzy.
 *                 The coupling caps between the stages keep the lows from about 30 Hz. The two in a row are what
 *                 make the long, even sustain: by the second the signal is all but square
 *   Tone          the passive tone stack: a low-pass (39 k into 10 nF, 408 Hz) and a high-pass (4 nF into 22 k,
 *                 1.8 kHz) blended by the Tone pot. Between the two corners both are falling off, which is the
 *                 Muff's dip in the mids around 900 Hz; Tone at zero is the dark low-pass alone, at full the bright
 *                 high-pass alone
 *   Volume        Q4's recovery gain and the volume pot: at noon about as loud as the block switched off, whatever
 *                 Sustain is (a table measured on the test recording), -15 to +15 dB around that
 *
 * The clipping stages run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Muff : os::Effect<Muff> {
    static constexpr os::Info info = os::Info{"Muff", os::Kind::Drive}.id("lib.muff").author("Open Stomp");
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob sustain{"Sustain", 0.0f, 1.0f, 0.6f};

    /* dB to add at Sustain 0, 1/4, 1/2, 3/4, 1, so that Volume at noon matches the block switched off */
    static constexpr float LOUDNESS[5] = {-6.04f, -7.38f, -7.70f, -7.80f, -7.88f};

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

    /* one clipping stage at 4x: the gain, the diodes (a soft clip at +-0.6 V, its bias a little off centre), the
     * feedback cap (above 3.2 kHz it shunts the stage, so the clipped edges come out rounded) and the coupling cap */
    struct Stage {
        static constexpr float BIAS = 0.08f;
        os::LowPass1 cap;
        os::HighPass1 couple;
        float tick(float v, float gain)
        {
            float u = 0.6f * os::sat((v * gain + BIAS) * (1.0f / 0.6f));
            return couple.tick(cap.tick(u));
        }
    };

    os::HighPass1 in_cap;
    os::LowPass1 low, high;                                    /* the tone stack's two halves (high: its hp()) */
    Oversample up;
    Stage q2, q3;
    os::DcBlock dc;
    os::Smooth drive, tone_mix, out;

    void init(os::Host &)
    {
        in_cap.set(50.0f, fs());
        low.set(408.0f, fs());
        high.set(1800.0f, fs());
        float f4 = 4.0f * fs();
        q2.cap.set(3200.0f, f4); q3.cap.set(3200.0f, f4);
        q2.couple.set(30.0f, f4); q3.couple.set(30.0f, f4);
    }
    void knobs_changed()
    {
        drive.to(5.0f * os::db_to_gain(os::lin(sustain, -40.0f, 6.0f)));
        tone_mix.to(tone);
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + os::table(LOUDNESS, sustain)));
    }
    void block() { drive.glide(glide_k()); tone_mix.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]) * drive.at(frac(i));
        Stage &a = q2, &b = q3;
        up.run(w, n, [&a, &b](float v) { return b.tick(a.tick(v, 20.0f), 20.0f); });
        for (int i = 0; i < n; i++) {
            float v = dc.tick(w[i]), t = tone_mix.at(frac(i));
            float lo = low.tick(v), hi = high.hp(v);           /* (high.hp: v minus its 1.8 kHz low part) */
            y[i] = (lo + (hi - lo) * t) * out.at(frac(i));
        }
    }
};
OS_EFFECT(Muff)
