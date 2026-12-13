/* Fuzz Fact: a two-transistor germanium fuzz whose bias, gain and stability are all on knobs (a Fuzz Factory): from
 * a smooth, full fuzz to gated, sputtering, "velcro" sounds, and with Stab down, squeals and howls of its own.
 * Volts throughout (1.0 = 1 V). Its stages:
 *
 *   Q1      the first germanium transistor: x5, clipping unevenly (a sharp swing one way, soft the other)
 *   Gate    Q1's bias, starved: below full, a dead zone opens around Q1's resting point (up to 0.5 V one way and a
 *           third of that the other), so soft playing and the end of each note fall into it and are cut off. The
 *           signal crossing it in bursts is the sputter
 *   Drive   Q2's gain (the pot on its emitter): x1 to x60
 *   Comp    Q2's bias and its feedback. Full: Q2 sits mid-way and clips both swings alike, a smooth, compressed
 *           fuzz. Lower: Q2 clips one swing much sooner, and its bias follows the playing more (a follower of its
 *           output, 2 ms in, 150 ms out, pushing it toward cut-off): thinner, brighter and spittier, the decay
 *           breaking up into a buzz
 *   Stab    the power and the parts that keep the circuit stable. Below 0.55 a little of Q2's output leaks
 *           back to Q1's input through a resonance (a band-pass whose pitch, 80 Hz to 3 kHz, Gate and Comp move,
 *           as on the original): with enough Drive the loop takes off and oscillates by itself; the guitar then
 *           plays into the squeal. Gate down stops it (the dead zone swallows it)
 *   output  the output cap (the lows below 60 Hz cut) and a soft top (8 kHz). Vol at noon is about as loud as the
 *           block switched off, whatever Drive is (a table measured on the test recording at Gate and Comp's
 *           defaults), -15 to +15 dB around that
 *
 * The transistors and the feedback loop run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct FuzzFact : os::Effect<FuzzFact> {
    static constexpr os::Info info = os::Info{"Fuzz Fact", os::Kind::Drive}.id("lib.fuzz-fact").author("Open Stomp");
    os::Knob vol{"Vol", 0.0f, 1.0f, 0.5f};
    os::Knob gate{"Gate", 0.0f, 1.0f, 1.0f};
    os::Knob comp{"Comp", 0.0f, 1.0f, 0.8f};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.7f};
    os::Knob stab{"Stab", 0.0f, 1.0f, 1.0f};

    /* dB to add at Drive 0, 1/4, 1/2, 3/4, 1, so that Vol at noon matches the block switched off */
    static constexpr float LOUDNESS[5] = {-9.85f, -15.55f, -18.48f, -19.86f, -20.53f};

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

    /* the circuit at 4x; its settings for this block, worked out from the knobs */
    struct Circuit {
        float gain = 1.0f, dead = 0.0f, ceil = 1.0f, follow = 0.0f, loop = 0.0f;
        os::Envelope bias;                                     /* Q2's bias, moved by the playing */
        os::Svf ring;                                          /* the feedback's resonance */
        float last = 0.0f;                                     /* Q2's last output */
        float tick(float v)
        {
            ring.tick(last);
            float u = os::asym_clip(5.0f * v + loop * ring.band, 0.5f, 0.2f, 0.8f);             /* Q1 */
            float d = dead, lo = -0.33f * dead;                                              /* the starved bias */
            u = u > d ? u - d : u < lo ? u - lo : 0.0f;
            float s = follow * bias.tick(last);
            last = os::asym_clip(gain * u - s, 0.5f, 0.0f, ceil);                            /* Q2 */
            return last;
        }
    };

    os::HighPass1 in_cap, out_cap;
    os::LowPass1 top;
    Oversample up;
    Circuit c;
    os::DcBlock dc;
    os::Smooth gain, out;

    void init(os::Host &)
    {
        in_cap.set(40.0f, fs());
        out_cap.set(60.0f, fs());
        top.set(8000.0f, fs());
        c.bias.set(2.0f, 150.0f, 4.0f * fs());
    }
    void knobs_changed()
    {
        float g = 1.0f - gate;
        c.dead = 0.5f * g * g;
        c.ceil = os::lin(comp, 0.25f, 0.9f);
        c.follow = os::lin(comp, 0.8f, 0.05f);
        float t = os::clamp((0.55f - stab) * (1.0f / 0.55f), 0.0f, 1.0f);
        c.loop = 2.0f * t * t;                                 /* (takes off near 0.45 at Drive 0.7, 0.2 at Drive 0) */
        c.ring.set(os::exp_map(0.5f * (gate + comp), 80.0f, 3000.0f), 0.6f, 4.0f * fs());
        gain.to(os::db_to_gain(os::lin(drive, 0.0f, 36.0f)));
        out.to(os::db_to_gain(os::lin(vol, -15.0f, 15.0f) + os::table(LOUDNESS, drive)));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]);
        Circuit &k = c;
        float dg = (gain.cur - gain.prev) / (float)(4 * n);       /* (Drive, ramped across the block) */
        k.gain = gain.prev;
        up.run(w, n, [&k, dg](float v) { k.gain += dg; return k.tick(v); });
        for (int i = 0; i < n; i++) y[i] = top.tick(out_cap.tick(dc.tick(w[i]))) * out.at(frac(i));
    }
};
OS_EFFECT(FuzzFact)
