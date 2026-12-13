/* OC2: an analog octave divider, one and two octaves under what is played, mixed with the dry guitar. Like the
 * original, it doesn't shift the pitch: it counts the note's cycles and flips the signal's polarity in time with them.
 *
 *   fundamental   the guitar through a 50 Hz high-pass and a low-pass (two poles at 280 Hz, one at 450 Hz): mostly
 *                 the note's fundamental, the wave that is switched
 *   comparators   two Schmitt triggers, each on its own, steeper low-pass of that wave: four poles at 150 Hz for
 *                 low notes (whose second harmonic is often stronger than the fundamental and would make a single
 *                 comparator count twice per cycle) and two at 200 Hz for the rest. The low one counts while it
 *                 still sees a fifth of the playing level. Each is armed when its wave dips below a threshold that
 *                 follows the level (30 % of the recent peak) and fires as it rises through zero again; the flip
 *                 then waits for the switched wave's own next zero crossing, so the octaves have no steps
 *   flip-flops    the first toggles on every cycle (a square at half the note's frequency), the second on every
 *                 other toggle of the first (a quarter)
 *   switches      the wave times +-1 from the first flip-flop: a voice an octave down that keeps the note's
 *                 envelope and its rounded shape; times both flip-flops: two octaves down. A soft gate fades them
 *                 out under the hiss, and a low-pass at 1.5 kHz smooths them
 *   Direct Level, Oct 1, Oct 2   the three levels mixed: the dry guitar (80 %: as loud as bypass) and the octaves
 *                 (at 80 % about as loud as the dry guitar)
 *
 * As on the original, it tracks one note at a time: chords, and notes high on the neck, make it stumble, which is part
 * of the sound. */
#pragma once
#include "os/osfx.h"

struct Oc2 : os::Effect<Oc2> {
    static constexpr os::Info info = os::Info{"OC2", os::Kind::Drive}.id("lib.oc2").author("Open Stomp");
    os::Knob direct{"Direct Level", 0.0f, 1.0f, 0.8f, os::Unit::Percent};
    os::Knob oct1{"Oct 1", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob oct2{"Oct 2", 0.0f, 1.0f, 0.0f, os::Unit::Percent};

    static constexpr float OCT_GAIN = 4.2f;                    /* the octaves' make-up: their filter loses level */

    /* a Schmitt trigger on one detection filter: armed below -threshold, it fires as the wave rises through zero */
    struct Schmitt {
        float env = 0;
        bool armed = false;
        bool tick(float v, float k_rel)
        {
            float a = os::abs(v);
            env = a > env ? a : env + (a - env) * k_rel;
            float h = 0.3f * env;
            if (h < 0.00003f) h = 0.00003f;                    /* (-90 dBFS: under the hiss left after the filters) */
            if (v < -h) armed = true;
            else if (armed && v >= 0.0f) { armed = false; return true; }
            return false;
        }
    };

    os::HighPass1 low_cut;
    os::Biquad lp_a, heavy_a, heavy_b, light;
    os::LowPass1 lp_b, smooth1, smooth2;
    Schmitt low_note, high_note;
    float level = 0, k_rel = 0, last = 0;
    float s1 = 1.0f, s2 = 1.0f;                                /* the flip-flops */
    bool due = false;

    void init(os::Host &)
    {
        low_cut.set(50.0f, fs());
        lp_a.lowpass(280.0f, 0.6f, fs());
        lp_b.set(450.0f, fs());
        heavy_a.lowpass(150.0f, 0.7071f, fs());
        heavy_b.lowpass(150.0f, 0.7071f, fs());
        light.lowpass(200.0f, 0.7071f, fs());
        smooth1.set(1500.0f, fs());
        smooth2.set(1500.0f, fs());
        k_rel = 1.0f - os::exp2(-1.44269504f / (0.06f * fs()));   /* the thresholds' memory: 60 ms */
    }
    void reset()
    {
        low_cut.reset(); lp_a.reset(); lp_b.reset(); heavy_a.reset(); heavy_b.reset(); light.reset();
        smooth1.reset(); smooth2.reset();
        low_note = Schmitt(); high_note = Schmitt();
        level = last = 0; s1 = s2 = 1.0f; due = false;
    }
    void run(const float *x, float *y, int n)
    {
        for (int i = 0; i < n; i++) {
            float d = ramp(direct, i) * 1.25f;
            float o1 = ramp(oct1, i) * OCT_GAIN, o2 = ramp(oct2, i) * OCT_GAIN;
            float w = lp_b.tick(lp_a.tick(low_cut.tick(x[i])));
            float aw = os::abs(w);
            level = aw > level ? aw : level + (aw - level) * k_rel;
            bool lo = low_note.tick(heavy_b.tick(heavy_a.tick(w)), k_rel);
            bool hi = high_note.tick(light.tick(w), k_rel);
            /* a low note (energy left under the heavy filter): count its cycles there, where its second harmonic
               is gone; a higher one: on the lighter filter */
            if (low_note.env > 0.2f * level ? lo : hi) due = true;
            if (due && w >= 0.0f && last < 0.0f) {             /* a cycle, at the wave's own zero crossing */
                due = false;
                s1 = -s1;                                      /* the first flip-flop */
                if (s1 > 0.0f) s2 = -s2;                       /* every other toggle: the second */
            }
            last = w;
            float e2 = level * level, gate = e2 / (e2 + 1.0e-5f);   /* (-50 dBFS: half way) */
            float v1 = smooth1.tick(w * s1 * gate), v2 = smooth2.tick(w * s1 * s2 * gate);
            y[i] = x[i] * d + v1 * o1 + v2 * o2;
        }
    }
};
OS_EFFECT(Oc2)
