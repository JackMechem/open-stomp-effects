/* M80 DI: a bass DI and preamp with a distortion channel (an MXR M80 Bass D.I.+): a clean channel with an active
 * three-band EQ and a Color switch, and a distortion channel, a hard, buzzy op-amp-and-diodes distortion blended
 * with the clean bass so the low end stays whole. Volts throughout (1.0 = 1 V).
 *
 *   Channel     Clean: the bass through the EQ alone. Dist: Blend mixes the distortion in (switching glides over
 *               a few milliseconds, so it doesn't click)
 *   split       the bass is split in two by a 1-pole crossover at 100 Hz (the low part and the rest, which add up
 *               to the bass exactly): the low part always plays clean, so the fundamental stays whole and in phase;
 *               the rest is what Blend crossfades with the distortion, and what the distortion gets
 *   distortion  the distortion channel's circuit:
 *     Distortion  an op-amp's gain, +18 to +52 dB. Its gain-bandwidth (3 MHz, as a TL072's) rounds the top off as
 *                 the gain rises: a 1-pole low-pass from 20 kHz down to 3 kHz. Its output can't swing past its rails
 *                 (about +-4.2 V on 9 V)
 *     diodes      into a pair of silicon diodes to ground through 1 k (os::DiodeClipper, solved from the diode
 *                 equation): a hard clip near +-0.6 V
 *     tone        a 2nd-order low-pass at 4 kHz. The distortion is levelled (a table over Distortion, measured on a
 *                 bass DI), so Blend crossfades two sides about as loud as each other
 *   Blend       the clean bass against the distortion (above the split)
 *   EQ          on both channels, active: Bass +-18 dB (a shelf at 80 Hz), Mid +-14 dB at 500 Hz, Treble +-16 dB (a
 *               shelf at 4 kHz)
 *   Color       a preset curve on top of the EQ: the lows and highs lifted and the mids pulled down (+4 dB at
 *               70 Hz, -5 dB at 700 Hz, +4 dB from 3.5 kHz), a modern, scooped bass sound. It fades in and out
 *   Volume      the output, -15 to +15 dB; at noon, with the EQ flat, about as loud as the block switched off
 *
 * The op-amp and the diodes run at 4x, with IIR half-band filters (below). The original has a volume for each
 * channel; here one Volume serves both, the distortion levelled to the clean channel. */
#pragma once
#include "os/osfx.h"

struct M80Di : os::Effect<M80Di> {
    static constexpr os::Info info = os::Info{"M80 DI", os::Kind::Drive}.id("lib.m80-di").author("Open Stomp");
    static constexpr const char *OFF_ON[2] = {"Off", "On"};
    static constexpr const char *CHANNEL[2] = {"Clean", "Dist"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob distortion{"Distortion", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob bass{"Bass", -18.0f, 18.0f, 0.0f, os::Unit::dB};
    os::Knob mid{"Mid", -14.0f, 14.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -16.0f, 16.0f, 0.0f, os::Unit::dB};
    os::Knob color{"Color", OFF_ON, 2, 0};
    os::Knob channel{"Channel", CHANNEL, 2, 1};

    /* dB to add to the distortion at Distortion 0, 1/4, 1/2, 3/4, 1, so that it is about as loud as the clean side */
    static constexpr float LOUDNESS[5] = {-13.27f, -15.98f, -17.38f, -18.03f, -18.35f};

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
        void reset() { for (float &v : s) v = 0.0f; }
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
        void reset() { u1.reset(); d1.reset(); u2.reset(); d2.reset(); }
    };

    /* the op-amp (its gain-bandwidth and rails) and the diodes, at 4x */
    struct Clipper {
        os::LowPass1 gbw;
        os::DiodeClipper diodes;
        float tick(float v)
        {
            float o = 4.2f * os::sat(gbw.tick(v) * (1.0f / 4.2f));
            return diodes.tick(o);
        }
    };

    os::LowPass1 split;
    os::Biquad tone, eq_bass, eq_mid, eq_treble, col_lo, col_mid, col_hi;
    Oversample up;
    Clipper clip;
    os::DcBlock dc;
    os::Smooth gain, wet, out, dist_on, color_on;

    void init(os::Host &)
    {
        split.set(100.0f, fs());
        tone.lowpass(4000.0f, 0.70710678f, fs());
        clip.diodes.set(1000.0f, os::diode::Si, 5.0f);
        col_lo.low_shelf(70.0f, 4.0f, fs());
        col_mid.peak(700.0f, 0.8f, -5.0f, fs());
        col_hi.high_shelf(3500.0f, 4.0f, fs());
    }
    void reset()                                               /* (keeps the diode table) */
    {
        split.reset(); tone.reset(); eq_bass.reset(); eq_mid.reset(); eq_treble.reset();
        col_lo.reset(); col_mid.reset(); col_hi.reset(); up.reset(); clip.gbw.reset(); dc.reset();
        gain.reset(); wet.reset(); out.reset(); dist_on.reset(); color_on.reset();
    }
    void knobs_changed()
    {
        eq_bass.low_shelf(80.0f, bass, fs());
        eq_mid.peak(500.0f, 0.8f, mid, fs());
        eq_treble.high_shelf(4000.0f, treble, fs());
        float g = os::db_to_gain(os::lin(distortion, 18.0f, 52.0f));
        float bw = 3.0e6f / g;                                 /* (the op-amp's gain-bandwidth) */
        clip.gbw.set(os::clamp(bw, 3000.0f, 20000.0f), 4.0f * fs());
        gain.to(g);
        wet.to(os::db_to_gain(os::table(LOUDNESS, distortion)));
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f)));
        dist_on.to((float)channel.index());
        color_on.to((float)color.index());
    }
    void block()
    {
        float k = glide_k();
        gain.glide(k); wet.glide(k); out.glide(k);
        float fast = k * 4.0f > 1.0f ? 1.0f : k * 4.0f;        /* (the switches: a few milliseconds) */
        dist_on.glide(fast); color_on.glide(fast);
    }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK], h[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) {
            h[i] = split.hp(x[i]);                             /* (the rest; x[i] - h: the low part) */
            w[i] = h[i] * gain.at(frac(i));
        }
        Clipper &c = clip;
        up.run(w, n, [&c](float v) { return c.tick(v); });
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            float d = tone.tick(dc.tick(w[i])) * wet.at(f);
            float m = x[i] + (d - h[i]) * ramp(blend, i) * dist_on.at(f);
            m = eq_treble.tick(eq_mid.tick(eq_bass.tick(m)));
            float col = col_hi.tick(col_mid.tick(col_lo.tick(m)));
            y[i] = (m + (col - m) * color_on.at(f)) * out.at(f);
        }
    }
};
OS_EFFECT(M80Di)
