/* M87 Comp: a clean bass compressor built around a VCA (an MXR M87 Bass Compressor): the gain cell is a VCA, which
 * adds no colour of its own, and the level it reacts to is the signal's RMS, not its peaks, so it evens out a bass
 * line without the grab and grit of a FET compressor.
 *
 *   Input     the gain into the compressor, -12 to +18 dB. The threshold is fixed (-22 dB RMS): more Input means
 *             more compression
 *   detector  an RMS detector: the signal squared, averaged over about 5 ms (long enough that a low B's own cycles
 *             don't ripple the gain much), in dB. Beside it a fast peak follower (10 ms to let go), counted 3 dB
 *             down (where a sine's RMS sits under its peak): the detector takes the larger, so a pluck after a
 *             rest is caught at once instead of 5 ms late, while a held note is still measured by its RMS
 *   Attack    0.05 to 20 ms: how fast the gain comes down once the level is over the threshold
 *   Release   50 to 1,100 ms: how fast it comes back up. Attack and Release are the gain's ballistics, in dB
 *   Ratio     2:1 to 20:1, a knob: from gentle levelling to near limiting. A soft knee 4 dB wide
 *   VCA       the gain, applied clean
 *   Output    -15 to +15 dB of make-up. At noon about as loud as the block switched off, whatever Input and Ratio
 *             are: the make-up is the gain reduction worked out for a bass played at a typical level (-15 dB RMS)
 *
 * The detector is fed forward (it measures the input, not the output), as a VCA compressor's is. */
#pragma once
#include "os/osfx.h"

struct M87Comp : os::Effect<M87Comp> {
    static constexpr os::Info info = os::Info{"M87 Comp", os::Kind::Drive}.id("lib.m87-comp").author("Open Stomp");
    os::Knob input{"Input", 0.0f, 1.0f, 0.5f};
    os::Knob output{"Output", 0.0f, 1.0f, 0.5f};
    os::Knob ratio{"Ratio", 2.0f, 20.0f, 4.0f, os::Unit::Ratio, os::Taper::Log};
    os::Knob attack{"Attack", 0.05f, 20.0f, 2.0f, os::Unit::ms, os::Taper::Log};
    os::Knob release{"Release", 50.0f, 1100.0f, 300.0f, os::Unit::ms, os::Taper::Log};

    static constexpr float THRESHOLD = -22.0f, KNEE = 4.0f, PLAYING = -15.0f;   /* (dB RMS) */

    float ms = 0.0f, k_ms = 0.0f;                              /* the RMS detector: mean square, its coefficient */
    float pk = 0.0f, k_pk = 0.0f;                              /* the peak follower, its release */
    float gr = 0.0f, k_att = 0.0f, k_rel = 0.0f;               /* the gain reduction (dB, <= 0), its ballistics */
    bool primed = false;
    os::Smooth drive, slope, level;

    void init(os::Host &)
    {
        k_ms = 1.0f - os::exp2(-1.44269504f / (0.005f * fs()));
        k_pk = os::exp2(-1.44269504f / (0.010f * fs()));
    }
    static float reduction_db(float over, float sl)            /* (<= 0; sl: 1/ratio - 1) */
    {
        float u = os::clamp(over + 0.5f * KNEE, 0.0f, KNEE);
        return sl * (u * u * (0.5f / KNEE) + __builtin_fmaxf(over - 0.5f * KNEE, 0.0f));
    }
    void knobs_changed()
    {
        float in_db = os::lin(input, -12.0f, 18.0f), sl = 1.0f / ratio - 1.0f;
        drive.to(os::db_to_gain(in_db));
        slope.to(sl);
        k_att = 1.0f - os::exp2(-1.44269504f / (attack * 0.001f * fs()));
        k_rel = 1.0f - os::exp2(-1.44269504f / (release * 0.001f * fs()));
        /* make-up: what a bass at the playing level loses, so Output at noon is about the block switched off */
        float makeup = -in_db - reduction_db(PLAYING + in_db - THRESHOLD, sl);
        level.to(os::db_to_gain(os::lin(output, -15.0f, 15.0f) + makeup));
    }
    void block() { drive.glide(glide_k()); slope.glide(glide_k()); level.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        if (!primed) {                                         /* start at the playing level, not at silence */
            float s = 0.0f;
            for (int i = 0; i < n; i++) { float v = x[i] * drive.cur; s += v * v; }
            ms = s / (float)n;
            gr = reduction_db(osm::db(os::sqrt(ms) + 1e-9f) - THRESHOLD, slope.cur);
            primed = true;
        }
        float m = ms, p = pk, g = gr, ka = k_att, kr = k_rel;
        for (int i = 0; i < n; i++) {
            float f = frac(i), v = x[i] * drive.at(f), a = os::abs(v);
            m += k_ms * (v * v - m);
            p = a > p ? a : p * k_pk;
            float sq = __builtin_fmaxf(m, 0.5f * p * p);       /* (the RMS, or the peak 3 dB down) */
            float target = reduction_db(0.5f * osm::db(sq + 1e-12f) - THRESHOLD, slope.at(f));
            g += (target - g) * (target < g ? ka : kr);
            y[i] = v * os::db_to_gain(g) * level.at(f);
        }
        ms = m; pk = p; gr = g;
    }
};
OS_EFFECT(M87Comp)
