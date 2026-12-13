/* AO Bass: a modern bass distortion with two voices (a Darkglass Alpha-Omega): Alpha, tight and punchy with a smooth
 * mid-focused grind, and Omega, raw, raspy and brutal, with Mod to morph from one to the other, blended with the
 * clean bass so the low end stays whole, then a cut-down EQ on the mix.
 *
 *   split    the bass is split in two by a 1-pole crossover (the low part and the rest, which add up to the bass
 *            exactly): the low part always plays clean, at any Blend, so the fundamental stays whole and in phase;
 *            the rest is what Blend crossfades with the drive, and what the drive gets
 *   Grunt    the lows going into the drive: Cut splits at 250 Hz (tight, the clean lows carrying the bottom), Flat
 *            at 80 Hz, Fat at 80 Hz and adds 6 dB below 150 Hz into the drive (thick and woolly)
 *   Attack   the highs going into the drive: Cut -6 dB, Flat, Boost +6 dB (a shelf at 2.5 kHz): more or less clank
 *   Drive    the gain of both voices: Alpha +12 to +44 dB, Omega 6 dB more
 *   Alpha    a 4 dB lift at 700 Hz into a symmetric soft clip (os::sat: op-amp gain with clipping diodes in its
 *            feedback): round, even, compressed. A 1-pole low-pass at 4.5 kHz after it
 *   Omega    the highs pushed (+8 dB from 1 kHz, +4 dB at 1.8 kHz) into a hard, lopsided clip (diodes to ground, one
 *            side clipping lower than the other): raw, buzzy, gnarly. A 1-pole low-pass at 7 kHz after it
 *   Mod      morphs Alpha into Omega (a crossfade of the two clipped voices). Each voice is levelled (a table over
 *            Drive, measured on a bass DI), so Mod and Blend move between sides about as loud as each other
 *   Blend    the clean bass against the drive (above the split); a 2nd-order low-pass at 8 kHz on the drive side
 *   EQ       on the mix, two of the original's six bands: Bass +-12 dB (a shelf at 80 Hz), Mids +-12 dB at 500 Hz
 *   Master   the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * Both voices clip at 4x: each gets its own IIR half-band upsampler (below), they are crossfaded at 4x and share
 * one downsampler. The original's Level (the drive side's level) is left out: the voices are levelled instead. */
#pragma once
#include "os/osfx.h"

struct AoBass : os::Effect<AoBass> {
    static constexpr os::Info info = os::Info{"AO Bass", os::Kind::Drive}.id("lib.ao-bass").author("Open Stomp");
    static constexpr const char *GRUNT[3] = {"Cut", "Flat", "Fat"};
    static constexpr const char *ATTACK[3] = {"Cut", "Flat", "Boost"};
    os::Knob master{"Master", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.5f};
    os::Knob mod{"Mod", 0.0f, 1.0f, 0.3f};
    os::Knob bass{"Bass", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob mids{"Mids", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob grunt{"Grunt", GRUNT, 3, 1};
    os::Knob attack{"Attack", ATTACK, 3, 1};

    /* dB to add to each voice at Drive 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side */
    static constexpr float LOUD_A[5] = {-10.15f, -15.88f, -19.04f, -20.48f, -21.03f};
    static constexpr float LOUD_O[5] = {-13.82f, -16.72f, -18.04f, -18.61f, -18.87f};

    /* ---- 4x oversampling: two 2x steps, each a pair of all-pass chains (a polyphase IIR half-band filter: the
     * classic elliptic design, as in Laurent de Soras' HIIR; coefficients worked out for these two steps).
     * 48 -> 96 kHz: 6 all-passes, flat to 20 kHz, -75 dB from 28 kHz; 96 -> 192 kHz: 3, -64 dB from 76 kHz. Its
     * phase isn't linear, which a drive doesn't mind, and it costs a fraction of a long FIR. Here split in two:
     * Up (one per voice) and Down (one, after the crossfade). */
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
    static constexpr float C1[6] = {0.066691630f, 0.235677025f, 0.441964767f, 0.634402038f, 0.795088604f, 0.932599892f};
    static constexpr float C2[3] = {0.100660052f, 0.364796481f, 0.746955542f};
    struct Up {
        Allpasses<6> u1;
        Allpasses<3> u2;
        void run(float x, float *p)                            /* one sample in, four out (in time order) */
        {
            float a, b;
            u1.up(C1, x, a, b);
            u2.up(C2, a, p[0], p[1]);
            u2.up(C2, b, p[2], p[3]);
        }
    };
    struct Down {
        Allpasses<6> d1;
        Allpasses<3> d2;
        float run(const float *p)
        {
            float e = d2.down(C2, p[0], p[1]);
            float l = d2.down(C2, p[2], p[3]);
            return d1.down(C1, e, l);
        }
    };

    os::LowPass1 split;
    os::Biquad grunt_fat, attack_shelf, alpha_lift, omega_shelf, omega_peak, drive_lp, eq_bass, eq_mids;
    Up up_a, up_o;
    Down down;
    os::LowPass1 lp_a, lp_o;                                   /* (at 4x) */
    os::DcBlock dc;
    os::Smooth gain, mix_a, mix_o, out;
    os::Smooth fat_db, attack_db;                              /* (the switches' shelves glide: no clicks) */
    float fat_made = 99.0f, attack_made = 99.0f;

    void init(os::Host &)
    {
        alpha_lift.peak(700.0f, 0.8f, 4.0f, fs());
        omega_shelf.high_shelf(1000.0f, 8.0f, fs());
        omega_peak.peak(1800.0f, 1.0f, 4.0f, fs());
        drive_lp.lowpass(8000.0f, 0.70710678f, fs());
        lp_a.set(4500.0f, 4.0f * fs());
        lp_o.set(7000.0f, 4.0f * fs());
    }
    void knobs_changed()
    {
        int g = grunt.index(), a = attack.index();
        split.set(g == 0 ? 250.0f : 80.0f, fs());   /* (a jump is safe: the two parts always add up) */
        fat_db.to(g == 2 ? 6.0f : 0.0f);
        attack_db.to(a == 0 ? -6.0f : a == 2 ? 6.0f : 0.0f);
        eq_bass.low_shelf(80.0f, bass, fs());
        eq_mids.peak(500.0f, 0.8f, mids, fs());
        gain.to(os::db_to_gain(os::lin(drive, 12.0f, 44.0f)));
        mix_a.to(os::db_to_gain(os::table(LOUD_A, drive)) * (1.0f - mod));
        mix_o.to(os::db_to_gain(os::table(LOUD_O, drive)) * (float)mod);
        out.to(os::db_to_gain(os::lin(master, -15.0f, 15.0f)));
    }
    void block()
    {
        float k = glide_k(), fast = k * 4.0f > 1.0f ? 1.0f : k * 4.0f;   /* (the switches: a few milliseconds) */
        gain.glide(k); mix_a.glide(k); mix_o.glide(k); out.glide(k);
        fat_db.glide(fast); attack_db.glide(fast);
        if (os::abs(fat_db - fat_made) > 0.01f) {
            grunt_fat.low_shelf(150.0f, fat_db, fs());
            fat_made = fat_db;
        }
        if (os::abs(attack_db - attack_made) > 0.01f) {
            attack_shelf.high_shelf(2500.0f, attack_db, fs());
            attack_made = attack_db;
        }
    }
    void run(const float *x, float *y, int n)
    {
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float h = split.hp(x[i]);                         /* (the rest; x[i] - h: the low part) */
            float s = attack_shelf.tick(grunt_fat.tick(h)) * gain.at(f);
            float pa[4], po[4], q[4];
            up_a.run(alpha_lift.tick(s), pa);
            up_o.run(omega_peak.tick(omega_shelf.tick(s)) * 2.0f, po);   /* (Omega: 6 dB more) */
            float ka = mix_a.at(f), ko = mix_o.at(f);
            for (int j = 0; j < 4; j++)
                q[j] = ka * lp_a.tick(os::sat(pa[j])) + ko * lp_o.tick(os::asym_clip(po[j], 0.7f, 0.6f, 0.55f));
            float d = drive_lp.tick(dc.tick(down.run(q)));
            float m = x[i] + (d - h) * ramp(blend, i);
            y[i] = eq_mids.tick(eq_bass.tick(m)) * out.at(f);
        }
    }
};
OS_EFFECT(AoBass)
