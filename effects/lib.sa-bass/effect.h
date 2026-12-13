/* SA Bass: an all-analogue bass amp in a box (a SansAmp Bass Driver DI, v2): a tube bass amp and its speaker
 * cabinet, from a clean, round, slightly scooped DI to a fat, fuzzy grind, blended with the bass as it comes in, then
 * an active three-band EQ on the mix.
 *
 *   clean     the bass as it comes in
 *   amp side  the tube amp emulation:
 *     Presence  a treble lift into the drive, 0 to +9 dB from 2.5 kHz, and after it a peak at 3.2 kHz, 0 to +8 dB:
 *               more upper harmonics and more cut. At zero, a smooth, dark amp
 *     Drive     the gain, +4 to +40 dB, into a tube-like stage: a soft clip (os::sat) leaning to one side, so it
 *               adds even harmonics and squashes the peaks softly, as a driven valve does; a 2nd-order 8 kHz
 *               low-pass at 4x (the valve's Miller capacitance) rounds the fizz
 *     speaker   the cabinet emulation: a 2nd-order low-pass at 4.5 kHz, a 3 dB scoop at 450 Hz and a bump of 3 dB at
 *               100 Hz (the box's thump). The amp side is levelled (a table over Drive, measured on a bass DI), so
 *               Blend crossfades two sides about as loud as each other
 *   Blend     the clean bass against the amp side
 *   EQ        on the mix, active as on the original: Bass +-12 dB (a shelf at 80 Hz), Mid +-12 dB at 500 Hz or
 *             1 kHz (Mid Shift), Treble +-12 dB (a shelf at 3.5 kHz)
 *   Level     the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The drive stage runs at 4x, with IIR half-band filters (below). The original's Bass Shift switch (40 / 80 Hz) is
 * left out to keep to eight knobs; Bass plays at 80 Hz. */
#pragma once
#include "os/osfx.h"

struct SaBass : os::Effect<SaBass> {
    static constexpr os::Info info = os::Info{"SA Bass", os::Kind::Drive}.id("lib.sa-bass").author("Open Stomp");
    static constexpr const char *SHIFT[2] = {"500 Hz", "1 kHz"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.4f};
    os::Knob presence{"Presence", 0.0f, 1.0f, 0.4f};
    os::Knob bass{"Bass", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob shift{"Mid Shift", SHIFT, 2, 0};
    os::Knob treble{"Treble", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    /* dB to add to the amp side at Drive 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side */
    static constexpr float LOUDNESS[5] = {-4.52f, -12.51f, -17.56f, -19.47f, -20.15f};

    /* ---- 4x oversampling: two 2x steps, each a pair of all-pass chains (a polyphase IIR half-band filter: the
     * classic elliptic design, as in Laurent de Soras' HIIR; coefficients worked out for these two steps).
     * 48 -> 96 kHz: 6 all-passes, flat to 20 kHz, -75 dB from 28 kHz; 96 -> 192 kHz: 3, -64 dB from 76 kHz. Its
     * phase isn't linear, which a drive doesn't mind, and it costs a fraction of a long FIR. */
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

    /* the tube-like stage at 4x: a soft clip biased to one side (the bias taken off again, so silence stays
     * silence), then the Miller capacitance */
    struct Tube {
        os::Biquad miller;
        static constexpr float BIAS = 0.3f;
        float tick(float v)
        {
            constexpr float off = BIAS * (27.0f + BIAS * BIAS) / (27.0f + 9.0f * BIAS * BIAS);   /* sat(BIAS) */
            return miller.tick(os::sat(v + BIAS) - off);
        }
    };

    os::Biquad pre_presence, post_presence, cab_lp, cab_scoop, cab_thump, eq_bass, eq_mid, eq_treble;
    Oversample up;
    Tube tube;
    os::DcBlock dc;
    os::Smooth gain, wet, out;

    void init(os::Host &)
    {
        tube.miller.lowpass(8000.0f, 0.70710678f, 4.0f * fs());
        cab_lp.lowpass(4500.0f, 0.75f, fs());
        cab_scoop.peak(450.0f, 0.7f, -3.0f, fs());
        cab_thump.peak(100.0f, 0.9f, 3.0f, fs());
    }
    void knobs_changed()
    {
        pre_presence.high_shelf(2500.0f, 9.0f * presence, fs());
        post_presence.peak(3200.0f, 0.8f, 8.0f * presence, fs());
        eq_bass.low_shelf(80.0f, bass, fs());
        eq_mid.peak(shift.index() ? 1000.0f : 500.0f, 0.8f, mid, fs());
        eq_treble.high_shelf(3500.0f, treble, fs());
        gain.to(os::db_to_gain(os::lin(drive, 4.0f, 40.0f)));
        wet.to(os::db_to_gain(os::table(LOUDNESS, drive)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { gain.glide(glide_k()); wet.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = pre_presence.tick(x[i]) * gain.at(frac(i));
        Tube &t = tube;
        up.run(w, n, [&t](float v) { return t.tick(v); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), b = ramp(blend, i);
            float a = cab_thump.tick(cab_scoop.tick(cab_lp.tick(post_presence.tick(dc.tick(w[i]))))) * wet.at(f);
            float m = x[i] + (a - x[i]) * b;
            y[i] = eq_treble.tick(eq_mid.tick(eq_bass.tick(m))) * out.at(f);
        }
    }
};
OS_EFFECT(SaBass)
