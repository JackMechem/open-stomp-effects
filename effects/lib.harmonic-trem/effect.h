/* Harmonic Trem: the harmonic tremolo of Fender's early-60s brown amps. The guitar is split at Crossover into its
 * lows and highs (each two one-pole filters, as the amp's RC networks), and the oscillator turns one band up while
 * it turns the other down: the lows and highs pulse against each other. The overall level barely moves; what
 * moves is the tone, a soft, swirling throb close to a slow phaser.
 *
 * The two bands are summed with the highs upside down, as the amp's phase inverter hands them over, so with both
 * at the same level the sum is flat but its phase turns through the crossover; as the levels move apart a broad
 * hump and dip slide around it. That is what gives the brownface its watery, almost-vibrato sound.
 *
 * The oscillator is a sine (the amp's phase-shift oscillator), Speed 1 .. 10 Hz. Intensity sets how far each band
 * swings: at full, each one goes from silent to twice its level. The output is scaled so its loudness stays the
 * same at any Intensity.
 *
 * Stereo: both sides pulse alike; a stereo input's two sides each get their own filters and stay apart. A mono
 * block plays the left side. */
#pragma once
#include "os/osfx.h"

struct HarmonicTrem : os::Effect<HarmonicTrem> {
    static constexpr os::Info info = os::Info{"Harmonic Trem", os::Kind::Mod}.id("lib.harmonic-trem")
                                         .author("Open Stomp").stereo();
    os::Knob speed{"Speed", 1.0f, 10.0f, 4.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob intensity{"Intensity", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob crossover{"Crossover", 150.0f, 2000.0f, 500.0f, os::Unit::Hz, os::Taper::Log};

    /* one side's split: the lows through two one-poles, the highs the high part of two one-poles */
    struct Split {
        os::LowPass1 l1, l2, h1, h2;
        void set(float hz, float fs) { l1.set(hz, fs); l2.a = h1.a = h2.a = l1.a; }
        void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
        float tick(float x, float gl, float gh)
        {
            float lo = l2.tick(l1.tick(x));
            float hi = h2.hp(h1.hp(x));
            return gl * lo - gh * hi;
        }
    };

    Split sl, sr;
    os::Lfo lfo;
    float d0 = 0.0f, d1 = 0.0f, n0 = 1.0f, n1 = 1.0f;          /* the swing and the output scale, last block / now */

    void reset() { sl.reset(); sr.reset(); lfo.ph = 0.0f; }
    void knobs_changed()
    {
        sl.set(crossover, fs());
        sr.set(crossover, fs());
    }
    void block()
    {
        lfo.block(speed, n(), fs());
        d0 = d1; n0 = n1;
        d1 = intensity;
        n1 = 1.0f / os::sqrt(1.0f + 0.5f * d1 * d1);           /* (each band's mean square: 1 + d^2 / 2) */
    }
    /* this sample's band gains */
    void gains(float &gl, float &gh)
    {
        float f = frac(), d = d0 + (d1 - d0) * f, g = n0 + (n1 - n0) * f, s = d * lfo.next();
        gl = g * (1.0f + s);
        gh = g * (1.0f - s);
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float gl, gh;
        gains(gl, gh);
        return sl.tick(x, gl, gh);
    }
    void sample(float &l, float &r)
    {
        float gl, gh;
        gains(gl, gh);
        l = sl.tick(l, gl, gh);
        r = sr.tick(r, gl, gh);
    }
};
OS_EFFECT(HarmonicTrem)
