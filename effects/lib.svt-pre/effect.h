/* SVT Pre: a classic Ampeg bass preamp and its overdrive (an SCR-DI): the Ampeg tone stack with its Ultra Lo and
 * Ultra Hi switches, and the Scrambler, a valve-like grind with a hint of the old Scrambler's octave-up rasp,
 * blended with the clean bass. No speaker cabinet: full range, like a DI.
 *
 *   clean      the bass as it comes in
 *   Scrambler  the grind, blended in:
 *     input      a 1-pole high-pass at 30 Hz, a 3 dB lift at 700 Hz
 *     Drive      the gain, +6 to +36 dB. A little of the signal's rectified copy is added before the valve stage
 *                (from 10 % at zero to 35 % at full): the full-wave rectifier of the 1969 Scrambler, which puts an
 *                octave up into the grind. Then a triode stage (soft one way, harder the other: even harmonics), a
 *                coupling cap, and a second, push-pull stage that squashes it softly (os::sat)
 *     tone       a DC blocker and a 2nd-order low-pass at 5 kHz: grit without fizz. The Scrambler side is levelled (a table over
 *                Drive, measured on a bass DI), so Blend crossfades two sides about as loud as each other
 *   Blend      the clean bass against the Scrambler (0: the preamp alone, clean)
 *   EQ         on the mix, the original's ranges: Bass -14 to +14 dB (a shelf at 60 Hz: all of it at 40 Hz and
 *              below), Mid -11 to +5 dB at the Freq chosen (220, 500 or 800 Hz; a broad peak, Q 0.7), Treble -15 to
 *              +16 dB (a shelf at 2.5 kHz: all of it at 4 kHz and up)
 *   Ultra      Lo: +1 dB at 40 Hz and a 10 dB dip at 500 Hz (the scooped Ampeg sound); Hi: +5 dB at 8 kHz; or both.
 *              The filters fade in and out over a few milliseconds, so switching doesn't click
 *   Volume     the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The Scrambler's stages run at 4x, with IIR half-band filters (below). The original's mid is at 500 Hz alone; the
 * Freq switch borrows three of the SVT amp's mid frequencies. */
#pragma once
#include "os/osfx.h"

struct SvtPre : os::Effect<SvtPre> {
    static constexpr os::Info info = os::Info{"SVT Pre", os::Kind::Drive}.id("lib.svt-pre").author("Open Stomp");
    static constexpr const char *FREQ[3] = {"220 Hz", "500 Hz", "800 Hz"};
    static constexpr const char *ULTRA[4] = {"Off", "Lo", "Hi", "Both"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.4f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob bass{"Bass", -14.0f, 14.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -11.0f, 5.0f, 0.0f, os::Unit::dB};
    os::Knob freq{"Freq", FREQ, 3, 1};
    os::Knob treble{"Treble", -15.0f, 16.0f, 0.0f, os::Unit::dB};
    os::Knob ultra{"Ultra", ULTRA, 4, 0};

    /* dB to add to the Scrambler side at Drive 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side */
    static constexpr float LOUDNESS[5] = {-9.12f, -13.76f, -16.19f, -17.36f, -17.91f};
    static constexpr float MID_HZ[3] = {220.0f, 500.0f, 800.0f};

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

    /* the Scrambler at 4x: the rectified copy, the triode, a coupling cap, the push-pull stage */
    struct Scrambler {
        os::HighPass1 couple;
        float octave = 0.2f;
        float tick(float v)
        {
            float t = os::asym_clip(v + octave * os::abs(v), 0.35f, 0.6f, 0.75f);
            return os::sat(1.8f * couple.tick(t));
        }
    };

    os::HighPass1 in_hp;
    os::Biquad lift, tone, eq_bass, eq_mid, eq_treble, ultra_lo, ultra_mid, ultra_hi;
    Oversample up;
    Scrambler scr;
    os::DcBlock dc;
    os::Smooth gain, wet, out, lo_on, hi_on;

    void init(os::Host &)
    {
        in_hp.set(30.0f, fs());
        dc.set(5.0f, fs());
        lift.peak(700.0f, 0.8f, 3.0f, fs());
        ultra_lo.low_shelf(45.0f, 1.5f, fs());
        ultra_mid.peak(500.0f, 0.6f, -10.0f, fs());
        ultra_hi.high_shelf(5000.0f, 5.5f, fs());
        tone.lowpass(5000.0f, 0.70710678f, fs());
        scr.couple.set(15.0f, 4.0f * fs());
    }
    void knobs_changed()
    {
        int u = ultra.index();
        lo_on.to(u == 1 || u == 3 ? 1.0f : 0.0f);
        hi_on.to(u >= 2 ? 1.0f : 0.0f);
        eq_bass.low_shelf(60.0f, bass, fs());
        eq_mid.peak(MID_HZ[freq.index()], 0.7f, mid, fs());
        eq_treble.high_shelf(2500.0f, treble, fs());
        scr.octave = os::lin(drive, 0.1f, 0.35f);
        gain.to(os::db_to_gain(os::lin(drive, 6.0f, 36.0f)));
        wet.to(os::db_to_gain(os::table(LOUDNESS, drive)));
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f)));
    }
    void block()
    {
        float k = glide_k(), fast = k * 4.0f > 1.0f ? 1.0f : k * 4.0f;   /* (the switches: a few milliseconds) */
        gain.glide(k); wet.glide(k); out.glide(k); lo_on.glide(fast); hi_on.glide(fast);
    }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = lift.tick(in_hp.tick(x[i])) * gain.at(frac(i));
        Scrambler &s = scr;
        up.run(w, n, [&s](float v) { return s.tick(v); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), b = ramp(blend, i);
            float d = tone.tick(dc.tick(w[i])) * wet.at(f);   /* (the rectifier leaves a DC offset) */
            float m = x[i] + (d - x[i]) * b;
            m = eq_treble.tick(eq_mid.tick(eq_bass.tick(m)));
            m += (ultra_mid.tick(ultra_lo.tick(m)) - m) * lo_on.at(f);     /* (the switches fade the filters in) */
            m += (ultra_hi.tick(m) - m) * hi_on.at(f);
            y[i] = m * out.at(f);
        }
    }
};
OS_EFFECT(SvtPre)
