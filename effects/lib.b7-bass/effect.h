/* B7 Bass: a modern bass preamp and distortion (a Darkglass B7K): an aggressive, growling drive blended with the
 * clean bass, so the low end stays whole however much grit is on top, then a four-band EQ on the mix.
 *
 *   clean     the bass as it comes in
 *   Grunt     shapes what goes into the drive: Cut takes the lows out from 300 Hz (a tight, clanky drive, the
 *             clean side carrying the bottom), Flat from 80 Hz, Fat adds 6 dB below 150 Hz (a thick, woolly drive)
 *   Drive     an op-amp's gain, 12 to 48 dB, into a hard-kneed clip (clipping diodes), then a low-pass at 6 kHz
 *             that keeps the fizz in hand. The drive side is levelled (a table over Drive, measured on the test
 *             recording), so Blend crossfades between two sides about as loud as each other
 *   Blend     the clean side against the drive side, above 100 Hz. Both are split there by a Linkwitz-Riley
 *             crossover (4th order; the drive side gets the same high-pass, so the two stay in phase): below it the
 *             bass always plays clean, at any Blend. The clean parts add up flat (only a phase turn around 100 Hz,
 *             not heard). Version 1 crossfaded the whole range, and the drive side's lows, turned in phase by
 *             Grunt's high-pass, cancelled the clean lows: -7 dB at 40-80 Hz with Blend at noon
 *   EQ        on the mix, as on the original: Bass +-12 dB (a shelf at 80 Hz), Lo Mid +-12 dB at 500 Hz, Hi Mid
 *             +-12 dB at 1.5 kHz, Treble +-12 dB (a shelf at 5 kHz)
 *   Level     the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The clipping runs at 4x, with IIR half-band filters (below). The original's Attack switch (the drive's highs) is
 * left out to keep to eight knobs; the drive side plays it at Flat. */
#pragma once
#include "os/osfx.h"

struct B7Bass : os::Effect<B7Bass> {
    static constexpr os::Info info =
        os::Info{"B7 Bass", os::Kind::Drive}.id("lib.b7-bass").author("Open Stomp").version(2);
    static constexpr const char *GRUNT[3] = {"Cut", "Flat", "Fat"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.5f};
    os::Knob grunt{"Grunt", GRUNT, 3, 1};
    os::Knob bass{"Bass", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob lo_mid{"Lo Mid", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob hi_mid{"Hi Mid", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    static constexpr float SPLIT_HZ = 100.0f;                /* (below it the bass always plays clean) */
    /* dB to add to the drive side at Drive 0, 1/4, 1/2, 3/4, 1 (per Grunt), so that it is about as loud as the
     * clean side */
    static constexpr float LOUDNESS[3][5] = {{-10.49f, -16.26f, -19.36f, -20.89f, -21.62f},
                                             {-11.16f, -16.70f, -19.63f, -21.04f, -21.71f},
                                             {-11.46f, -16.93f, -19.78f, -21.14f, -21.76f}};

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

    os::Biquad grunt_hp, grunt_fat, drive_lp, eq_bass, eq_lo, eq_hi, eq_treble;
    os::Biquad lo1, lo2, hi1, hi2, drive_hi1, drive_hi2;       /* (the split) */
    Oversample up;
    os::DcBlock dc;
    os::Smooth gain, wet, out;
    int at = -1;

    void init(os::Host &)
    {
        drive_lp.lowpass(6000.0f, 0.70710678f, fs());
        lo1.lowpass(SPLIT_HZ, 0.70710678f, fs());              /* (Linkwitz-Riley: two Butterworths each) */
        lo2.lowpass(SPLIT_HZ, 0.70710678f, fs());
        hi1.highpass(SPLIT_HZ, 0.70710678f, fs());
        hi2.highpass(SPLIT_HZ, 0.70710678f, fs());
        drive_hi1.highpass(SPLIT_HZ, 0.70710678f, fs());
        drive_hi2.highpass(SPLIT_HZ, 0.70710678f, fs());
    }
    void knobs_changed()
    {
        int g = grunt.index();
        if (g != at) {
            grunt_hp.highpass(g == 0 ? 300.0f : 80.0f, 0.70710678f, fs());
            if (g == 2) grunt_fat.low_shelf(150.0f, 6.0f, fs()); else grunt_fat.flat();
            at = g;
        }
        eq_bass.low_shelf(80.0f, bass, fs());
        eq_lo.peak(500.0f, 0.9f, lo_mid, fs());
        eq_hi.peak(1500.0f, 0.9f, hi_mid, fs());
        eq_treble.high_shelf(5000.0f, treble, fs());
        gain.to(os::db_to_gain(os::lin(drive, 12.0f, 48.0f)));
        float table[5];
        for (int i = 0; i < 5; i++) table[i] = LOUDNESS[g][i];
        wet.to(os::db_to_gain(os::table(table, drive)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { gain.glide(glide_k()); wet.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = grunt_fat.tick(grunt_hp.tick(x[i])) * gain.at(frac(i));
        up.run(w, n, [](float v) { return os::knee_clip(v, 0.4f); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), b = ramp(blend, i);
            float d = drive_lp.tick(dc.tick(w[i])) * wet.at(f);
            float l = lo2.tick(lo1.tick(x[i])), h = hi2.tick(hi1.tick(x[i]));   /* (the clean bass, split) */
            d = drive_hi2.tick(drive_hi1.tick(d));            /* (the drive above the split, in phase with h) */
            float m = l + h + (d - h) * b;
            y[i] = eq_treble.tick(eq_hi.tick(eq_lo.tick(eq_bass.tick(m)))) * out.at(f);
        }
    }
};
OS_EFFECT(B7Bass)
