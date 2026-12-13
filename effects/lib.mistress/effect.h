/* Mistress: a bucket-brigade flanger in the manner of the EHX Electric Mistress. The guitar goes into a BBD line
 * and the delayed signal is mixed with the dry one, half and half: the comb of notches that makes the jet sound.
 * Color feeds the line's output back into its input, which turns the notches into sharp, ringing peaks.
 *
 * The sweep, as on a BBD: a triangle LFO moves the BBD's clock, and the delay is the inverse of the clock. So the
 * delay lingers at the long end and races through the short end, where the comb opens out: the flanger's whoosh
 * comes at the top of each sweep. Range sets the long end (1.2 .. 10 ms; the short end stays at 0.3 ms).
 *
 * Filter Matrix (the Matrix knob on): the LFO stops, and Range sets the delay by hand, from 0.3 to 10 ms. The comb
 * stands still: chords ring out with a fixed metallic colour, and Color makes it ring harder.
 *
 * The BBD's character: its input and output filters (two-pole low-passes at 6.5 kHz, in the loop too, so the
 * repeats get darker as they ring) and its headroom (a soft saturation where the feedback goes back in, so a high
 * Color rings but never runs away). The line is read with a cubic, which keeps the top end as the delay moves.
 *
 * Stereo: the right side has its own line and loop, swept a half turn apart from the left (with Matrix on, set
 * 15 % longer), so the two combs move against each other. Both lines are fed the two sides' mix; a stereo input's
 * two sides stay apart in the dry path. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct Mistress : os::Effect<Mistress> {
    static constexpr os::Info info = os::Info{"Mistress", os::Kind::Mod}.id("lib.mistress").author("Open Stomp")
                                         .warm(15).stereo();
    static constexpr const char *MATRIX[2] = {"Off", "On"};
    os::Knob rate{"Rate", 0.05f, 5.0f, 0.3f, os::Unit::Hz, os::Taper::Log};
    os::Knob range{"Range", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob color{"Color", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob matrix{"Matrix", MATRIX, 2, 0};

    static constexpr float SHORT_MS = 0.3f;

    /* one side's BBD: its line, filters and loop */
    struct Bbd {
        os::Ring line;
        os::Biquad in_lp, out_lp;
        float wet = 0.0f;
        void reset() { line.clear(); in_lp.reset(); out_lp.reset(); wet = 0.0f; }
        float tick(float x, float d, float fb)
        {
            line.push(os::sat(in_lp.tick(x + fb * wet)));
            wet = out_lp.tick(line.cubic(d));
            return wet;
        }
    };

    Bbd left, right;
    os::Lfo lfo;
    os::Smooth delay_l, delay_r;                               /* the delays (samples), glided: the clock's lag */
    float fb = 0.0f, gain = 1.0f;

    void init(os::Host &h)
    {
        Bbd *both[2] = {&left, &right};
        for (Bbd *b : both) {
            b->line.init(h, 1024);                             /* 21 ms */
            b->in_lp.lowpass(6500.0f, 0.707f, fs());
            b->out_lp.lowpass(6500.0f, 0.707f, fs());
        }
        lfo.wave = os::Wave::Triangle;
    }
    void reset()
    {
        left.reset(); right.reset();
        lfo.ph = 0.0f;
        delay_l.reset(); delay_r.reset();
    }
    /* the delay at sweep position u (0: the long end, 1: the short end), the clock moving in a straight line */
    static float bbd_delay(float u, float d_long, float d_short)
    {
        return 1.0f / (1.0f / d_long + (1.0f / d_short - 1.0f / d_long) * u);
    }
    void block()
    {
        float ms = 0.001f * fs(), d_short = SHORT_MS * ms;
        if (matrix.index() == 1) {
            float d = os::exp_map(range, SHORT_MS, 10.0f) * ms;
            delay_l.to(d);
            delay_r.to(1.15f * d);
        } else {
            float d_long = os::exp_map(range, 1.2f, 10.0f) * ms;
            lfo.advance(rate, n(), fs());
            float ul = 0.5f + 0.5f * os::Lfo::shape(os::Wave::Triangle, lfo.ph);
            float p = lfo.ph + 0.5f;
            float ur = 0.5f + 0.5f * os::Lfo::shape(os::Wave::Triangle, p >= 1.0f ? p - 1.0f : p);
            delay_l.to(bbd_delay(ul, d_long, d_short));
            delay_r.to(bbd_delay(ur, d_long, d_short));
        }
        delay_l.glide(0.5f);                                   /* (fast enough to follow the LFO, smooth on a jump) */
        delay_r.glide(0.5f);
        fb = 0.92f * color;
        gain = 0.72f * (1.0f + color * (0.136f - 0.4f * color));   /* half and half, level-matched (measured) */
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float d = delay_l.at(frac()), g = gain;
        return g * (x + left.tick(x, d, fb));
    }
    void sample(float &l, float &r)
    {
        float f = frac(), dl = delay_l.at(f), dr = delay_r.at(f), g = gain, m = 0.5f * (l + r);
        float wl = left.tick(m, dl, fb), wr = right.tick(m, dr, fb);
        l = g * (l + wl);
        r = g * (r + wr);
    }
};
OS_EFFECT(Mistress)
