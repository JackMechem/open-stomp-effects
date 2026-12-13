/* Aggro: a bass overdrive after the saturation channel of a well-known bass amp (an Aguilar Agro): from warm,
 * tube-like grind to a full-on, snarling distortion, with a mid scoop and a presence control for the attack.
 * Volts throughout (1.0 = 1 V).
 *
 *   input        a coupling cap from 30 Hz
 *   low end      the lows are held back 9 dB below 180 Hz (a shelf) before the gain, and put back after the
 *                clipping (the same shelf the other way): the fundamental gets far less of the drive than the
 *                harmonics, so it stays big and round under the grind instead of farting out
 *   Saturation   the gain, 6 to 42 dB, into two clipping stages: a soft, lopsided one (a tube-like stage: even
 *                harmonics) and then a firmer, symmetric one, flat out at about 1 V. Low settings only round the
 *                peaks; high settings are a dense, compressed distortion
 *   cab-less top a fixed low-pass at 7 kHz after the clipping, so the distortion isn't fizzy straight into a DI
 *   Contour      a broad mid scoop at 900 Hz (Q 0.6), 0 to -14 dB: flat at zero, the classic scooped growl
 *                further up
 *   Presence     the attack: a shelf from 4 kHz, -20 to +6 dB, as on the original
 *   Level        the output, -15 to +15 dB; at noon about as loud as the block switched off at any Saturation (a
 *                table measured on a bass recording, with Contour and Presence at their defaults)
 *
 * The clipping runs at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct Aggro : os::Effect<Aggro> {
    static constexpr os::Info info = os::Info{"Aggro", os::Kind::Drive}.id("lib.aggro").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob contour{"Contour", 0.0f, 1.0f, 0.4f};
    os::Knob saturation{"Saturation", 0.0f, 1.0f, 0.5f};
    os::Knob presence{"Presence", -20.0f, 6.0f, 0.0f, os::Unit::dB};

    /* dB to add at Saturation 0, 1/4, 1/2, 3/4, 1 for Level at noon to match bypass */
    static constexpr float LOUDNESS[5] = {-9.50f, -16.12f, -19.62f, -20.92f, -21.30f};

    /* 4x oversampling around the clipping: two polyphase IIR half-band stages, each two chains of first-order
     * all-passes (Valenzuela and Constantinides' design, the formulas as in Laurent de Soras' HIIR; coefficients
     * worked out offline). 48 -> 96 kHz: flat to 20 kHz, -88 dB from 28 kHz; 96 -> 192 kHz: -85 dB from 76 kHz.
     * About a third of os::Oversample4's cost; its phase bends near 20 kHz, which a drive doesn't mind. */
    struct Up4 {
        template <int N> struct Chain {
            float x1[N] = {}, y1[N] = {};
            float tick(const float (&a)[N], float x)
            {
                for (int i = 0; i < N; i++) { float y = a[i] * (x - y1[i]) + x1[i]; x1[i] = x; y1[i] = y; x = y; }
                return x;
            }
        };
        static constexpr float A1[4] = {0.0506389195f, 0.3589579757f, 0.6914925242f, 0.9414809388f};
        static constexpr float B1[3] = {0.1842043130f, 0.5353462365f, 0.8238403803f};
        static constexpr float A2[2] = {0.0606901310f, 0.4743376600f};
        static constexpr float B2[2] = {0.2280113759f, 0.7955654776f};
        Chain<4> ua1, da1;
        Chain<3> ub1, db1;
        Chain<2> ua2, ub2, da2, db2;
        void reset() { *this = Up4(); }
        template <class F> void run(float *w, int n, F f)
        {
            for (int i = 0; i < n; i++) {
                float e = ua1.tick(A1, w[i]), o = ub1.tick(B1, w[i]);             /* 96 kHz */
                float s0 = f(ua2.tick(A2, e)), s1 = f(ub2.tick(B2, e));            /* 192 kHz, shaped */
                float s2 = f(ua2.tick(A2, o)), s3 = f(ub2.tick(B2, o));
                float d0 = 0.5f * (da2.tick(A2, s1) + db2.tick(B2, s0));           /* back to 96 kHz */
                float d1 = 0.5f * (da2.tick(A2, s3) + db2.tick(B2, s2));
                w[i] = 0.5f * (da1.tick(A1, d1) + db1.tick(B1, d0));               /* and 48 kHz */
            }
        }
    };

    os::HighPass1 in_cap;
    os::Biquad hold, restore, fizz, scoop, shelf;
    Up4 up;
    os::DcBlock dc;
    os::Smooth gain, out;
    float off = 0.0f;                                          /* the first stage's offset at rest */

    void init(os::Host &)
    {
        in_cap.set(30.0f, fs());
        hold.low_shelf(180.0f, -9.0f, fs());
        restore.low_shelf(180.0f, 9.0f, fs());
        fizz.lowpass(7000.0f, 0.70710678f, fs());
        off = os::sat(0.3f);
    }
    void knobs_changed()
    {
        gain.to(os::db_to_gain(os::lin(saturation, 6.0f, 42.0f)));
        scoop.peak(900.0f, 0.6f, -14.0f * contour, fs());
        shelf.high_shelf(4000.0f, presence, fs());
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(LOUDNESS, saturation)));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = hold.tick(in_cap.tick(x[i])) * gain.at(frac(i));
        /* stage one: soft, its bias off centre (the offset taken off), flat out at 1 V; stage two: twice the gain
         * into a firmer clip at 1 V */
        const float o = off;
        up.run(w, n, [o](float v) {
            float a = os::sat(v + 0.3f) - o;
            return os::knee_clip(2.0f * a, 0.5f);
        });
        for (int i = 0; i < n; i++) {
            float v = fizz.tick(restore.tick(dc.tick(w[i])));
            y[i] = shelf.tick(scoop.tick(v)) * out.at(frac(i));
        }
    }
};
OS_EFFECT(Aggro)
