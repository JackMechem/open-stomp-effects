/* Bass Muff: the bass version of the classic four-transistor fuzz (a Bass Big Muff Pi): the same thick, sustaining
 * wall of fuzz, its caps made larger so the lows go all the way through, its tone stack moved down to bass, a Bass
 * Boost switch, and the clean bass blended back in under the fuzz. Volts throughout (1.0 = 1 V). Its stages:
 *
 *   input stage   a transistor booster (Q1), about x5; its input cap passes everything above 15 Hz (the guitar
 *                 Muff's cuts from 50 Hz)
 *   Sustain       a pot into the first clipping stage: -40 dB at zero to +6 dB at full, on an audio taper
 *   two clipping  Q2 and Q3, each a common-emitter stage with a pair of silicon diodes in its feedback: gain about
 *   stages        x20 until the diodes conduct, then they hold the output near +-0.6 V (a soft clip, a little
 *                 lopsided as the transistor's own bias is). The cap across each stage's feedback resistor shunts
 *                 it above about 2.7 kHz, which rounds the clipped edges. The coupling caps between the stages
 *                 pass everything above about 12 Hz, so a low B comes out a fat square wave, not a buzz
 *   Tone          the passive tone stack, moved down for bass: a low-pass (39 k into 22 nF, 185 Hz) and a
 *                 high-pass (10 nF into 22 k, 720 Hz) blended by the Tone pot. Between the corners both fall off:
 *                 a dip in the low mids around 370 Hz. Tone at zero is the low-pass alone (deep and round), at full
 *                 the high-pass alone (a gnarly, biting top)
 *   Bass Boost    the switch: On adds 6 dB of lows below about 120 Hz to the fuzz (a shelf after the tone stack),
 *                 and takes 2 dB off the rest, so it is fuller rather than just louder
 *   Blend         the fuzz against the clean bass. The fuzz is levelled to match the clean side (a table over
 *                 Sustain, measured on a bass recording), so Blend crossfades two sides about as loud as each other.
 *                 Below 100 % the clean bass carries its own fundamental under the fuzz
 *   Volume        Q4's recovery gain and the volume pot: at noon about as loud as the block switched off, whatever
 *                 Sustain and Blend are, -15 to +15 dB around that
 *
 * The clipping stages run at 4x, with IIR half-band filters (below). The original's Dry position of the switch is
 * the Blend knob here: any share of clean bass, not just one. */
#pragma once
#include "os/osfx.h"

struct BassMuff : os::Effect<BassMuff> {
    static constexpr os::Info info = os::Info{"Bass Muff", os::Kind::Drive}.id("lib.bass-muff").author("Open Stomp");
    static constexpr const char *BOOST[2] = {"Off", "On"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob sustain{"Sustain", 0.0f, 1.0f, 0.6f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob bass_boost{"Bass Boost", BOOST, 2, 0};

    /* dB to add to the fuzz at Sustain 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean bass */
    static constexpr float LOUDNESS[5] = {-4.20f, -4.90f, -5.10f, -5.10f, -5.10f};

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
     * feedback cap (it rounds the clipped edges) and the coupling cap */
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
    os::Biquad boost;
    Oversample up;
    Stage q2, q3;
    os::DcBlock dc;
    os::Smooth drive, tone_mix, wet, out;

    void init(os::Host &)
    {
        in_cap.set(15.0f, fs());
        low.set(185.0f, fs());
        high.set(720.0f, fs());
        float f4 = 4.0f * fs();
        q2.cap.set(2700.0f, f4); q3.cap.set(2700.0f, f4);
        q2.couple.set(12.0f, f4); q3.couple.set(12.0f, f4);
        dc.set(5.0f, fs());
    }
    void knobs_changed()
    {
        bool on = bass_boost.index() == 1;
        if (on) boost.low_shelf(120.0f, 6.0f, fs()); else boost.flat();
        drive.to(5.0f * os::db_to_gain(os::lin(sustain, -40.0f, 6.0f)));
        tone_mix.to(tone);
        /* (Bass Boost On: the lows up, the rest 2 dB down) */
        wet.to(os::db_to_gain(os::table(LOUDNESS, sustain) - (on ? 2.0f : 0.0f)));
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f)));
    }
    void block() { drive.glide(glide_k()); tone_mix.glide(glide_k()); wet.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = in_cap.tick(x[i]) * drive.at(frac(i));
        Stage &a = q2, &b = q3;
        up.run(w, n, [&a, &b](float v) { return b.tick(a.tick(v, 20.0f), 20.0f); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), v = dc.tick(w[i]), t = tone_mix.at(f);
            float lo = low.tick(v), hi = high.hp(v);           /* (high.hp: v minus its 720 Hz low part) */
            float fz = boost.tick(lo + (hi - lo) * t) * wet.at(f);
            y[i] = (x[i] + (fz - x[i]) * ramp(blend, i)) * out.at(f);
        }
    }
};
OS_EFFECT(BassMuff)
