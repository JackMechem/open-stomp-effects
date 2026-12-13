/* Freq Shifter: moves every frequency of the guitar up or down by the same number of hertz. Unlike a pitch shifter
 * this breaks the harmony between a note's partials: a few hertz mixed with the dry sound gives an endless phaser
 * that only ever climbs (or falls), tens of hertz a woozy detune, hundreds a clangorous, bell-like sound. Here:
 *
 *   Hilbert    two chains of four all-pass sections (each in z^-2, one chain a sample late) whose outputs stay 90
 *              degrees apart from 20 Hz to 21 kHz (within 0.83 degrees: the other sideband ~43 dB down). The
 *              coefficients are a minimax design made for this effect
 *   shifting   the pair (the analytic signal) times a sine and cosine at the Shift frequency, the two products
 *              added or subtracted: one sideband only, moved up (or down) by Shift
 *   Sweep, Sweep Rate   a sine moves Shift by up to 3 octaves each way, 0.05 to 10 Hz
 *   Feedback   the shifted sound fed back into the shifter: each trip round moves it by Shift again, so the
 *              notches it makes with the dry sound climb (or fall) without end, the barber-pole sound
 *   Mix        the shifted sound against the dry one, at equal power (50 %: both at -3 dB, the deepest notches);
 *              the level is trimmed for Feedback's build-up
 *
 * Stereo, as the original's two outputs: the left side is shifted in the Direction chosen and the right side the
 * other way, so with a small Shift the sweep climbs on one side while it falls on the other. Each side has its own
 * shifter and feedback, and the two sides of a stereo input stay apart. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct FreqShifter : os::Effect<FreqShifter> {
    static constexpr os::Info info = os::Info{"Freq Shifter", os::Kind::Mod}.id("lib.freq-shifter").author("Open Stomp")
                                         .stereo();
    os::Knob shift{"Shift", 0.1f, 2000.0f, 0.6f, os::Unit::Hz, os::Taper::Log};
    static constexpr const char *DIRS[2] = {"Up", "Down"};
    os::Knob dir{"Direction", DIRS, 2, 0};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob feedback{"Feedback", 0.0f, 0.9f, 0.4f, os::Unit::Percent};
    os::Knob sweep{"Sweep", 0.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob sweep_rate{"Sweep Rate", 0.05f, 10.0f, 0.3f, os::Unit::Hz, os::Taper::Log};

    /* the all-pass coefficients (each section: y[n] = c (x[n] + y[n-2]) - x[n-2]) */
    static constexpr float CA[4] = {0.48486893f, 0.87996088f, 0.97773705f, 0.99765396f};   /* one sample late */
    static constexpr float CB[4] = {0.16422993f, 0.73842908f, 0.94752350f, 0.99113103f};

    struct Chain {                                             /* four sections in z^-2 */
        float xs[2][4] = {}, ys[2][4] = {};                    /* (two banks, taken in turn: bank p holds n - 2) */
        float tick(float x, const float (&c)[4], int p)
        {
            float *xp = xs[p], *yp = ys[p];
            for (int j = 0; j < 4; j++) {
                float y = c[j] * (x + yp[j]) - xp[j];
                xp[j] = x; yp[j] = y;
                x = y;
            }
            return x;
        }
        void reset() { for (int j = 0; j < 4; j++) xs[0][j] = xs[1][j] = ys[0][j] = ys[1][j] = 0.0f; }
    };
    struct Side {
        Chain a, b;
        float late = 0, last = 0;                              /* chain A's sample delay; the last output */
        int p = 0;
        os::HighPass1 low_cut;
        /* x in; returns x shifted by the oscillator (c, s), up (sign +1) or down (-1) */
        float tick(float x, float fb, float c, float s, float sign)
        {
            float v = low_cut.tick(x) + fb * last;
            float q = late;                                    /* chain A, a sample late: 90 degrees behind B */
            late = a.tick(v, CA, p);
            float i = b.tick(v, CB, p);
            p ^= 1;
            last = i * c - sign * q * s;
            return last;
        }
        void reset() { a.reset(); b.reset(); late = last = 0.0f; p = 0; }
    };

    Side left, right;
    os::Lfo lfo;
    os::Smooth dry, wet, fb;
    float c = 1.0f, s = 0.0f, cw = 1.0f, sw = 0.0f, dc = 0.0f, ds = 0.0f;   /* the oscillator and its turn */
    float sign = 1.0f;

    void init(os::Host &) { left.low_cut.set(15.0f, fs()); right.low_cut.set(15.0f, fs()); }
    void reset() { left.reset(); right.reset(); dry.reset(); wet.reset(); fb.reset(); }
    void knobs_changed()
    {
        sign = dir.index() == 0 ? 1.0f : -1.0f;
        float m = mix, f = feedback;
        dry.to(os::cos(0.5f * os::pi * m));
        wet.to(os::sin(0.5f * os::pi * m) * os::sqrt(1.0f - f * f));   /* (the loop's build-up, on average) */
        fb.to(f);
    }
    void block()
    {
        dry.glide(glide_k()); wet.glide(glide_k()); fb.glide(glide_k());
        lfo.block(sweep_rate, n(), fs());
        float hz = shift * os::exp2(3.0f * sweep * lfo.a);
        if (hz > 0.45f * fs()) hz = 0.45f * fs();
        float w = os::two_pi * hz / fs();
        cw = os::cos(w);
        sw = os::sin(w);
        float g = 1.5f - 0.5f * (c * c + s * s);               /* keep the oscillator's level at 1 */
        c *= g;
        s *= g;
    }
    void turn()
    {
        float nc = c * cw - s * sw;
        s = s * cw + c * sw;
        c = nc;
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float f = frac();
        turn();
        float y = left.tick(x, fb.at(f), c, s, sign);
        return x * dry.at(f) + y * wet.at(f);
    }
    void sample(float &l, float &r)
    {
        float f = frac(), d = dry.at(f), w = wet.at(f), k = fb.at(f);
        turn();
        float yl = left.tick(l, k, c, s, sign), yr = right.tick(r, k, c, s, -sign);
        l = l * d + yl * w;
        r = r * d + yr * w;
    }
};
OS_EFFECT(FreqShifter)
