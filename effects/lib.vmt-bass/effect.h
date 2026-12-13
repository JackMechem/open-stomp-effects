/* VMT Bass: a vintage-voiced bass overdrive (a Darkglass Vintage Microtubes): warm, compressed, tube-like grit from
 * CMOS inverters run as amplifiers, with Era sweeping it from a mellow 70s amp to a brighter, punchier 80s-90s
 * grind, blended with the clean bass so the low end stays whole.
 *
 *   split    the bass is split in two by a 1-pole crossover (the low part and the rest, which add up to the bass
 *            exactly): the low part always plays clean, at any Blend, so the fundamental stays whole and in phase;
 *            the rest is what Blend crossfades with the drive, and what the drive gets
 *   Grunt    the lows going into the drive: Cut splits at 200 Hz, Flat at 70 Hz, Fat at 70 Hz and adds 6 dB below
 *            150 Hz into the drive
 *   Attack   the highs going into the drive: Cut -6 dB, Flat, Boost +6 dB (a shelf at 2 kHz)
 *   Era      before the drive: a lift at 500 Hz (+4 dB, vintage) giving way to a treble lift from 1.5 kHz (-3 to
 *            +4 dB); after it: a 2nd-order low-pass that opens from 1.8 kHz (vintage, dark and woolly) to 7 kHz
 *            (modern), and a peak at 2.5 kHz from -2 to +6 dB (the modern bite)
 *   Drive    the gain into two CMOS inverter stages, -8 to +30 dB into the first, x2 into the second. An unbuffered
 *            CMOS inverter with feedback is a soft, slightly lopsided amplifier (the two transistors aren't matched),
 *            so it rounds off like a valve: a soft clip (os::sat) with a small bias, each stage turning the signal
 *            over. A 1-pole low-pass at 6 kHz between the stages (the feedback cap). The drive side is levelled (a
 *            table over Drive, measured on a bass DI), so Blend crossfades two sides about as loud as each
 *            other
 *   Blend    the clean bass against the drive (above the split)
 *   Level    the output, -15 to +15 dB; at noon about as loud as the block switched off
 *
 * The CMOS stages run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct VmtBass : os::Effect<VmtBass> {
    static constexpr os::Info info = os::Info{"VMT Bass", os::Kind::Drive}.id("lib.vmt-bass").author("Open Stomp");
    static constexpr const char *GRUNT[3] = {"Cut", "Flat", "Fat"};
    static constexpr const char *ATTACK[3] = {"Cut", "Flat", "Boost"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.5f};
    os::Knob era{"Era", 0.0f, 1.0f, 0.4f};
    os::Knob grunt{"Grunt", GRUNT, 3, 1};
    os::Knob attack{"Attack", ATTACK, 3, 1};

    /* dB to add to the drive side at Drive 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side (Era
     * moves it by less than 0.5 dB) */
    static constexpr float LOUDNESS[5] = {2.87f, -6.30f, -13.99f, -18.50f, -20.37f};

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

    /* the two CMOS stages at 4x: each an inverter, soft and a little lopsided (the bias taken off again, so silence
     * stays silence), the feedback cap's low-pass between them */
    struct Cmos {
        os::LowPass1 cap;
        static float inverter(float v)
        {
            constexpr float B = 0.2f, off = B * (27.0f + B * B) / (27.0f + 9.0f * B * B);   /* sat(B) */
            return off - os::sat(v + B);                       /* (turns it over) */
        }
        float tick(float v) { return inverter(2.0f * cap.tick(inverter(v))); }
    };

    os::LowPass1 split;
    os::Biquad grunt_fat, attack_shelf, era_mid, era_treble, era_lp, era_bite;
    Oversample up;
    Cmos cmos;
    os::DcBlock dc;
    os::Smooth gain, wet, out;
    os::Smooth fat_db, attack_db;                              /* (the switches' shelves glide: no clicks) */
    float fat_made = 99.0f, attack_made = 99.0f;

    void init(os::Host &)
    {
        cmos.cap.set(6000.0f, 4.0f * fs());
        dc.set(5.0f, fs());
    }
    void knobs_changed()
    {
        int g = grunt.index(), a = attack.index();
        split.set(g == 0 ? 200.0f : 70.0f, fs());   /* (a jump is safe: the two parts always add up) */
        fat_db.to(g == 2 ? 6.0f : 0.0f);
        attack_db.to(a == 0 ? -6.0f : a == 2 ? 6.0f : 0.0f);
        float e = era;
        era_mid.peak(500.0f, 0.7f, os::lin(e, 4.0f, 0.0f), fs());
        era_treble.high_shelf(1500.0f, os::lin(e, -3.0f, 4.0f), fs());
        era_lp.lowpass(os::exp_map(e, 1800.0f, 7000.0f), 0.70710678f, fs());
        era_bite.peak(2500.0f, 0.9f, os::lin(e, -2.0f, 6.0f), fs());
        gain.to(os::db_to_gain(os::lin(drive, -8.0f, 30.0f)));
        wet.to(os::db_to_gain(os::table(LOUDNESS, drive)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block()
    {
        float k = glide_k(), fast = k * 4.0f > 1.0f ? 1.0f : k * 4.0f;   /* (the switches: a few milliseconds) */
        gain.glide(k); wet.glide(k); out.glide(k);
        fat_db.glide(fast); attack_db.glide(fast);
        if (os::abs(fat_db - fat_made) > 0.01f) {
            grunt_fat.low_shelf(150.0f, fat_db, fs());
            fat_made = fat_db;
        }
        if (os::abs(attack_db - attack_made) > 0.01f) {
            attack_shelf.high_shelf(2000.0f, attack_db, fs());
            attack_made = attack_db;
        }
    }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK], h[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            h[i] = split.hp(x[i]);                             /* (the rest; x[i] - h: the low part) */
            float s = attack_shelf.tick(grunt_fat.tick(h[i]));
            w[i] = era_treble.tick(era_mid.tick(s)) * gain.at(frac(i));
        }
        Cmos &c = cmos;
        up.run(w, n, [&c](float v) { return c.tick(v); });
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float d = era_bite.tick(era_lp.tick(dc.tick(w[i]))) * wet.at(f);
            y[i] = (x[i] + (d - h[i]) * ramp(blend, i)) * out.at(f);
        }
    }
};
OS_EFFECT(VmtBass)
