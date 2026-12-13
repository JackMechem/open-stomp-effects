/* VT Bass: an all-analogue Ampeg-style tube bass rig in a box (a SansAmp VT Bass): a valve preamp, a power amp that
 * sags and an 8x10 cabinet, blended with the bass as it comes in, then a three-band EQ. Darker, rounder and more
 * compressed than SA Bass, with a low-mid push and the cabinet's thick low end.
 *
 *   clean      the bass as it comes in
 *   amp side
 *     Character  the voicing and how hard the amp is hit, from a flip-top B-15 (fat, round and warm: +4 dB below
 *                120 Hz, the mids a touch down, 6 dB less gain) through an SVT (noon) to growl (the lows tight, a
 *                +7 dB push at 650 Hz, 8 dB more gain, and a brighter cabinet)
 *     Drive      the preamp's gain, -6 to +28 dB, into a triode stage: it clips softly where the grid conducts and
 *                harder where the valve cuts off (lopsided: even harmonics); a coupling cap and the valve's Miller
 *                capacitance (7 kHz) after it
 *     power amp  a push-pull pair: a symmetric soft clip (os::sat). Its drive sags on loud notes: an envelope of
 *                what goes in (10 ms on, 200 ms off) takes up to 6 dB off the power amp's input, so the attack
 *                squashes and the note blooms as it rings, as a valve amp's supply does
 *     cabinet    an 8x10: +2 dB at 60 Hz (the box's thump), +3 dB at 220 Hz, and a 2nd-order low-pass from
 *                2.6 kHz (B-15) to 4.2 kHz (growl): the dark top of a cab without a horn. No high-pass: the amp
 *                side keeps its lows in phase with the clean side (only a coupling cap at 8 Hz and a 5 Hz DC
 *                blocker), so blending never thins the bottom out. The amp side is levelled (a table over Drive and Character, measured on a bass DI), so Blend
 *                crossfades two sides about as loud as each other
 *   Blend      the clean bass against the amp side
 *   EQ         on the mix: Bass +-12 dB (a shelf at 60 Hz), Mid +-12 dB at 500 Hz, Treble +-12 dB (a shelf at
 *              2.5 kHz)
 *   Level      the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The two valve stages run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct VtBass : os::Effect<VtBass> {
    static constexpr os::Info info = os::Info{"VT Bass", os::Kind::Drive}.id("lib.vt-bass").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.75f, os::Unit::Percent};
    os::Knob treble{"Treble", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob bass{"Bass", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob character{"Character", 0.0f, 1.0f, 0.5f};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.4f};

    /* dB to add to the amp side at Drive 0, 1/4, 1/2, 3/4, 1 (rows: Character 0, 1/2, 1), so that it is about as
     * loud as the clean side */
    static constexpr float LOUDNESS[3][5] = {{3.11f, -4.95f, -11.78f, -15.17f, -15.50f},
                                             {-1.57f, -9.14f, -14.15f, -15.50f, -15.68f},
                                             {-6.40f, -12.61f, -15.21f, -15.36f, -16.03f}};

    /* ---- 4x oversampling: two 2x steps, each a pair of all-pass chains (a polyphase IIR half-band filter: the
     * classic elliptic design, as in Laurent de Soras' HIIR; coefficients worked out for these two steps).
     * 48 -> 96 kHz: 6 all-passes, flat to 20 kHz, -75 dB from 28 kHz; 96 -> 192 kHz: 3, -64 dB from 76 kHz. Its
     * phase isn't linear, which a drive doesn't mind, and it costs a fraction of a long FIR. (Here the shaper also
     * gets the sample's index: the sag is worked out per sample at 1x.) */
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
                p0 = f(p0, i); p1 = f(p1, i); p2 = f(p2, i); p3 = f(p3, i);
                float e = d2.down(C2, p0, p1);                /* (in this order: one filter, in time) */
                float l = d2.down(C2, p2, p3);
                w[i] = d1.down(C1, e, l);
            }
        }
    };

    /* the valves at 4x: the triode preamp stage, its coupling cap and Miller capacitance, then the power amp */
    struct Valves {
        os::HighPass1 couple;
        os::LowPass1 miller;
        static float triode(float v) { return os::asym_clip(v, 0.35f, 0.6f, 0.75f); }   /* (soft up, harder down) */
        float tick(float v, float drive_power)
        {
            float a = miller.tick(couple.tick(triode(v)));
            return os::sat(drive_power * a);
        }
    };

    os::Biquad voice_low, voice_mid, cab_thump, cab_mid, cab_lp, eq_bass, eq_mid, eq_treble;
    Oversample up;
    Valves v;
    os::Envelope sag_env;
    os::DcBlock dc;
    os::Smooth gain, wet, out;

    void init(os::Host &)
    {
        float f4 = 4.0f * fs();
        v.couple.set(8.0f, f4);
        v.miller.set(7000.0f, f4);
        sag_env.set(10.0f, 200.0f, fs());
        dc.set(5.0f, fs());
        cab_thump.peak(60.0f, 0.8f, 2.0f, fs());
        cab_mid.peak(220.0f, 0.9f, 3.0f, fs());
    }
    void knobs_changed()
    {
        float c = character;
        voice_low.low_shelf(120.0f, os::lin(c, 4.0f, -2.0f), fs());
        voice_mid.peak(650.0f, 0.7f, os::lin(c, -2.0f, 7.0f), fs());
        cab_lp.lowpass(os::exp_map(c, 2600.0f, 4200.0f), 0.85f, fs());
        eq_bass.low_shelf(60.0f, bass, fs());
        eq_mid.peak(500.0f, 0.8f, mid, fs());
        eq_treble.high_shelf(2500.0f, treble, fs());
        gain.to(os::db_to_gain(os::lin(drive, -6.0f, 28.0f) + os::lin(c, -6.0f, 8.0f)));
        /* (the levelling table, read across Drive and Character) */
        float r = os::clamp(c, 0.0f, 1.0f) * 2.0f;
        int row = r >= 1.0f ? 1 : 0;
        float a = os::table(LOUDNESS[row], drive), b = os::table(LOUDNESS[row + 1], drive);
        wet.to(os::db_to_gain(a + (b - a) * (r - (float)row)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { gain.glide(glide_k()); wet.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK], power[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            float s = voice_mid.tick(voice_low.tick(x[i])) * gain.at(frac(i));
            float e = sag_env.tick(s);
            power[i] = 1.6f / (1.0f + 0.33f * (e < 3.0f ? e : 3.0f));   /* (the sag: up to -6 dB) */
            w[i] = s;
        }
        Valves &k = v;
        up.run(w, n, [&k, &power](float s, int i) { return k.tick(s, power[i]); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), b = ramp(blend, i);
            float a = cab_lp.tick(cab_mid.tick(cab_thump.tick(dc.tick(w[i])))) * wet.at(f);
            float m = x[i] + (a - x[i]) * b;
            y[i] = eq_treble.tick(eq_mid.tick(eq_bass.tick(m))) * out.at(f);
        }
    }
};
OS_EFFECT(VtBass)
