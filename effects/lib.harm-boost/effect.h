/* Harm Boost: a clean bass boost with a little harmonic content (a Darkglass Harmonic Booster): a JFET-like stage
 * that thickens the notes and brings the attack forward without sounding driven, a two-way mid voicing, and a
 * two-knob EQ. Volts throughout (1.0 = 1 V).
 *
 *   Gain       0 to 20 dB into the stage: a soft curve with its bias off centre, as a JFET's, so what it adds is
 *              mostly the second harmonic (the octave above: warmth and growl rather than grit). At the bottom of
 *              Gain it is all but clean; at the top, peaks are rounded off and the notes bloom
 *   Mid        the voicing: Low, a broad lift of 4 dB at 500 Hz (thick, woody); High, the same lift at 1.2 kHz
 *              (the clank and the strings' edge)
 *   Bass       -15 to +15 dB, a shelf at 80 Hz
 *   Treble     a tilt, -12 to +12 dB: a split at 800 Hz, the highs turned up by half of it and the lows down by
 *              half (or the other way round): the whole sound leans brighter or darker around 800 Hz
 *   Level      the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off at
 *              any Gain (LOUDNESS, measured on a bass recording); up from there it is a clean boost
 *
 * The stage runs at 2x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct HarmBoost : os::Effect<HarmBoost> {
    static constexpr os::Info info = os::Info{"Harm Boost", os::Kind::Drive}.id("lib.harm-boost").author("Open Stomp");
    static constexpr const char *MID[2] = {"Low", "High"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.4f};
    os::Knob bass{"Bass", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", MID, 2, 0};

    /* dB to add at Gain 0, 1/4, 1/2, 3/4, 1 for Level at noon to match bypass */
    static constexpr float LOUDNESS[5] = {0.18f, -4.82f, -9.73f, -14.34f, -18.19f};

    /* 2x oversampling around the stage: one polyphase IIR half-band step, two chains of first-order all-passes
     * (Valenzuela and Constantinides' design, the formulas as in Laurent de Soras' HIIR; the coefficients of the
     * first step of the library's 4x oversampler): flat to 20 kHz, -88 dB from 28 kHz. A soft curve like this one
     * makes few harmonics high enough to need more. */
    struct Up2 {
        template <int N> struct Chain {
            float x1[N] = {}, y1[N] = {};
            float tick(const float (&a)[N], float x)
            {
                for (int i = 0; i < N; i++) { float y = a[i] * (x - y1[i]) + x1[i]; x1[i] = x; y1[i] = y; x = y; }
                return x;
            }
        };
        static constexpr float A[4] = {0.0506389195f, 0.3589579757f, 0.6914925242f, 0.9414809388f};
        static constexpr float B[3] = {0.1842043130f, 0.5353462365f, 0.8238403803f};
        Chain<4> ua, da;
        Chain<3> ub, db;
        template <class F> void run(float *w, int n, F f)
        {
            for (int i = 0; i < n; i++) {
                float s0 = f(ua.tick(A, w[i])), s1 = f(ub.tick(B, w[i]));        /* 96 kHz, shaped */
                w[i] = 0.5f * (da.tick(A, s1) + db.tick(B, s0));                   /* back to 48 kHz */
            }
        }
    };

    os::Biquad voice, eq_bass;
    os::LowPass1 tilt;
    Up2 up;
    os::DcBlock dc;
    os::Smooth drive, out, lo, hi;
    float off = 0.0f;                                          /* the stage's offset at rest */
    int at = -1;

    void init(os::Host &)
    {
        tilt.set(800.0f, fs());
        off = os::sat(0.35f);
    }
    void knobs_changed()
    {
        int m = mid.index();
        if (m != at) { voice.peak(m == 0 ? 500.0f : 1200.0f, 0.7f, 4.0f, fs()); at = m; }
        drive.to(os::db_to_gain(20.0f * gain));
        eq_bass.low_shelf(80.0f, bass, fs());
        lo.to(os::db_to_gain(-0.5f * treble));
        hi.to(os::db_to_gain(0.5f * treble));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(LOUDNESS, gain)));
    }
    void block() { float k = glide_k(); drive.glide(k); out.glide(k); lo.glide(k); hi.glide(k); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = x[i] * drive.at(frac(i));
        /* the stage: a soft curve, flat out at 2 V, biased off centre (the offset taken off) */
        const float o = off;
        up.run(w, n, [o](float v) { return 2.0f * (os::sat(v * 0.5f + 0.35f) - o); });
        for (int i = 0; i < n; i++) {
            float f = frac(i), v = voice.tick(dc.tick(w[i]));
            float l = tilt.tick(v), h = v - l;
            y[i] = eq_bass.tick(l * lo.at(f) + h * hi.at(f)) * out.at(f);
        }
    }
};
OS_EFFECT(HarmBoost)
