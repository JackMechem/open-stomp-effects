/* Twin Filter: two envelope filters at once for bass (an Aguilar Filter Twin). Each note sweeps two resonant
 * band-passes in opposite directions, one up and one down, so they cross like the formants of a voice: a quacky,
 * vowel-like "yow" on every note, with the dry bass blended underneath to keep the bottom.
 *
 *   envelope   the bass rectified and followed: it rises in 2 ms and falls as Decay says
 *   Threshold  where the filters start to move: the followed level in dB over the threshold (-50 to -10 dBFS),
 *              across 30 dB, is the sweep's position 0..1. Played below it the filters rest; the harder the note
 *              the further they go
 *   filters    two band-passes (TPT state-variable filters, Q 5, unity at their peaks), retuned every sample:
 *              the low one rises from 250 to 900 Hz, the high one falls from 2.4 kHz to 1.0 kHz. Together they
 *              move from an "ee"-like spread to an "ah"-like pair and back as the note dies. Their mix is a little
 *              saturated (the original's op-amps)
 *   Pitch      shifts both filters' ranges together, an octave down to an octave up
 *   Decay      how fast the filters return as the note dies away, 30 to 1,500 ms
 *   Blend      the filters against the dry bass: 0 % dry only, 50 % both in full (the low end whole under the
 *              filters), 100 % the filters alone
 *   Level      the output, -12 to +12 dB. At 0 dB about as loud as the block switched off at any Blend (the
 *              filters' loss is made up: a table over Blend, measured on a bass recording by its loudness) */
#pragma once
#include "os/osfx.h"

struct TwinFilter : os::Effect<TwinFilter> {
    static constexpr os::Info info = os::Info{"Twin Filter", os::Kind::Drive}.id("lib.twin-filter")
                                         .author("Open Stomp");
    os::Knob threshold{"Threshold", -50.0f, -10.0f, -36.0f, os::Unit::dB};
    os::Knob pitch{"Pitch", -1.0f, 1.0f, 0.0f};
    os::Knob decay{"Decay", 30.0f, 1500.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob level{"Level", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    static constexpr float LOW_A = 250.0f, LOW_B = 900.0f, HIGH_A = 2400.0f, HIGH_B = 1000.0f;
    static constexpr float K = 1.0f / 5.0f, HIGH_MIX = 0.7f, SPAN_DB = 30.0f;
    static constexpr float WET = 4.0f;                         /* the filters' gain (+12 dB): a bass's energy lies
                                                                  mostly below them */
    /* dB to add at Blend 0, 1/4, 1/2, 3/4, 1 (measured on a bass recording) */
    static constexpr float MAKEUP[5] = {0.0f, -0.40f, -1.13f, 2.98f, 6.79f};

    struct Band {                                              /* a TPT state-variable band-pass, unity at its peak */
        float s1 = 0.0f, s2 = 0.0f;
        float tick(float x, float g)
        {
            float a1 = 1.0f / (1.0f + g * (g + K)), a2 = g * a1, a3 = g * a2;
            float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            return K * v1;
        }
    };

    Band lo, hi;
    os::Envelope env;
    os::Smooth wet, dry, shift;
    float thr = 0.0f, ws = 0.0f;

    void init(os::Host &) { ws = os::pi / fs(); }
    void reset() { lo.s1 = lo.s2 = hi.s1 = hi.s2 = 0.0f; env.env = 0.0f; wet.reset(); dry.reset(); shift.reset(); }
    void knobs_changed()
    {
        env.set(2.0f, decay, fs());
        thr = threshold;
        shift.to(os::exp2(pitch) * ws);
        float lv = os::db_to_gain(level + os::table(MAKEUP, blend));
        wet.to(lv * os::clamp(2.0f * blend, 0.0f, 1.0f));     /* both full at noon, the other fading out beyond */
        dry.to(lv * os::clamp(2.0f - 2.0f * blend, 0.0f, 1.0f));
    }
    void block() { wet.glide(glide_k()); dry.glide(glide_k()); shift.glide(glide_k()); }
    static float tan_(float w) { float w2 = w * w; return w * (1.0f + w2 * (0.33333333f + 0.13333333f * w2)); }
    void run(const float *x, float *y, int n)
    {
        const float t = thr, inv_span = 1.0f / SPAN_DB;
        for (int i = 0; i < n; i++) {
            float f = frac(i), sh = shift.at(f);
            float e = env.tick(x[i]);
            float p = os::clamp((osm::db(e + 1e-9f) - t) * inv_span, 0.0f, 1.0f);
            /* the two filters, moving apart in pitch (their frequencies glide in ratios) */
            float fl = LOW_A * os::exp2(p * 1.84799691f);       /* 250 -> 900 Hz: log2(3.6) */
            float fh = HIGH_A * os::exp2(p * -1.26303441f);     /* 2.4 k -> 1 kHz: log2(1 / 2.4) */
            float w = lo.tick(x[i], tan_(fl * sh)) + HIGH_MIX * hi.tick(x[i], tan_(fh * sh));
            y[i] = os::sat(w * (WET / 1.5f)) * 1.5f * wet.at(f) + x[i] * dry.at(f);
        }
    }
};
OS_EFFECT(TwinFilter)
