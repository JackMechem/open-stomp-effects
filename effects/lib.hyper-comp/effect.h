/* Hyper Comp: a bus compressor for bass (a Darkglass Hyper Luminal), with three characters to choose from, a few
 * time settings instead of attack and release knobs, and a blend for parallel compression.
 *
 *   Compression  the threshold, -8 to -40 dBFS: more Compression, more of the playing is squeezed. The make-up
 *                follows it (a table per Mode, measured on a bass recording), so the level stays put
 *   Mode         the character:
 *                SMP  a bus compressor with its detector after the gain (fed back): 4:1, a wide soft knee
 *                     (10 dB), reacting to the RMS of what comes out. It leans on the playing gently and glues it
 *                     together
 *                DGT  fed forward from a peak detector: 10:1 with a hard knee (2 dB), its attack twice as fast.
 *                     Precise and tight: every pick held to the same height, the sustain left alone
 *                HYP  fed forward from the RMS: 20:1 above the threshold, and below it the quiet parts brought up
 *                     (2:1 upward, up to +10 dB, from 15 dB under the threshold; not the silence between notes),
 *                     then a soft clip that rounds what still sticks out. Everything pushed to the front: huge,
 *                     even, sustaining
 *   Time         the gain's attack and release together: Fast 0.5 ms / 80 ms, Medium 5 ms / 250 ms, Slow
 *                20 ms / 700 ms. Slower attack lets more of each pick through
 *   Blend        the compressed side against the clean bass, 0 to 100 % (parallel compression). Both sides are
 *                about as loud as each other
 *   Level        the output, -15 to +15 dB: at noon about as loud as the block switched off
 *
 * The RMS detectors average the signal squared over 10 ms (SMP) or 5 ms (HYP), so a low B's own cycles don't
 * ripple the gain much. */
#pragma once
#include "os/osfx.h"

struct HyperComp : os::Effect<HyperComp> {
    static constexpr os::Info info = os::Info{"Hyper Comp", os::Kind::Drive}.id("lib.hyper-comp").author("Open Stomp");
    static constexpr const char *TIMES[3] = {"Fast", "Medium", "Slow"};
    static constexpr const char *MODES[3] = {"SMP", "DGT", "HYP"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.8f, os::Unit::Percent};
    os::Knob compression{"Compression", 0.0f, 1.0f, 0.5f};
    os::Knob time{"Time", TIMES, 3, 1};
    os::Knob mode{"Mode", MODES, 3, 0};

    static constexpr float ATTACK[3] = {0.5f, 5.0f, 20.0f}, RELEASE[3] = {80.0f, 250.0f, 700.0f};   /* (ms) */
    static constexpr float RATIO[3] = {4.0f, 10.0f, 20.0f}, KNEE[3] = {10.0f, 2.0f, 6.0f};
    /* dB of make-up at Compression 0, 1/4, 1/2, 3/4, 1 (per Mode), so that the compressed side matches the clean */
    static constexpr float MAKEUP[3][5] = {{0.03f, 2.06f, 6.64f, 12.13f, 18.01f},
                                           {0.34f, 5.01f, 11.88f, 19.01f, 26.18f},
                                           {0.61f, 2.32f, 8.60f, 15.84f, 23.41f}};

    float ms = 0.0f, k_ms = 0.0f, k_ms5 = 0.0f, k_ms10 = 0.0f; /* RMS: the mean square, its coefficient */
    float pk = 0.0f, k_pk = 0.0f;                              /* DGT's peak follower */
    float gr = 0.0f, k_att = 0.0f, k_rel = 0.0f;               /* the gain (dB), its ballistics */
    float last = 0.0f;                                         /* SMP: the last sample out of the gain */
    float thr = -24.0f, sl = -0.75f, knee = 10.0f;
    int md = 0;
    bool primed = false;
    os::Smooth makeup, out;

    void init(os::Host &)
    {
        k_ms5 = 1.0f - os::exp2(-1.44269504f / (0.005f * fs()));
        k_ms10 = 1.0f - os::exp2(-1.44269504f / (0.010f * fs()));
        k_pk = 1.0f - os::exp2(-1.44269504f / (0.05f * fs()));
    }
    static float over_db(float over, float kn)                 /* how far over the threshold, through the knee */
    {
        float u = os::clamp(over + 0.5f * kn, 0.0f, kn);
        return u * u * (0.5f / kn) + __builtin_fmaxf(over - 0.5f * kn, 0.0f);
    }
    void knobs_changed()
    {
        md = mode.index();
        int t = time.index();
        thr = os::lin(compression, -8.0f, -40.0f);
        knee = KNEE[md];
        k_ms = md == 0 ? k_ms10 : k_ms5;                       /* (SMP averages longer: smoother in the loop) */
        /* fed forward: the gain comes down by (1 - 1/R) of the excess; fed back (SMP, measured after the gain):
         * by R - 1 of what is still over, which settles at the same R:1 */
        sl = md == 0 ? -(RATIO[0] - 1.0f) : 1.0f / RATIO[md] - 1.0f;
        float att = ATTACK[t] * (md == 1 ? 0.5f : 1.0f);
        k_att = 1.0f - os::exp2(-1.44269504f / (att * 0.001f * fs()));
        k_rel = 1.0f - os::exp2(-1.44269504f / (RELEASE[t] * 0.001f * fs()));
        float table[5];
        for (int i = 0; i < 5; i++) table[i] = MAKEUP[md][i];
        makeup.to(os::db_to_gain(os::table(table, compression)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { makeup.glide(glide_k()); out.glide(glide_k()); }
    /* the gain wanted now (dB), from the detector's level (dB) */
    float target(float lvl) const
    {
        float g = sl * over_db(lvl - thr, knee);
        if (md == 2) {                                         /* HYP: the quiet parts up, not the silence */
            float up = __builtin_fminf((thr - 15.0f - lvl) * 0.5f, 10.0f);
            g += __builtin_fmaxf(up, 0.0f) * os::clamp((lvl + 60.0f) * 0.1f, 0.0f, 1.0f);
        }
        return g < -40.0f ? -40.0f : g;
    }
    void run(const float *x, float *y, int n)
    {
        if (!primed) {                                         /* start at the playing level, not at silence */
            float s = 0.0f, p = 0.0f;
            for (int i = 0; i < n; i++) { s += x[i] * x[i]; p = __builtin_fmaxf(p, os::abs(x[i])); }
            ms = s / (float)n; pk = p;
            float lvl = md == 1 ? osm::db(pk + 1e-9f) : 0.5f * osm::db(ms + 1e-12f);
            gr = md == 0 ? sl / (1.0f - sl) * over_db(lvl - thr, knee) : target(lvl);   /* (SMP: where it settles) */
            primed = true;
        }
        float m = ms, p = pk, g = gr, prev = last;
        for (int i = 0; i < n; i++) {
            float f = frac(i), v = x[i], lvl;
            if (md == 1) {                                     /* DGT: peaks, instant up, 50 ms down */
                float a = os::abs(v);
                p = a > p ? a : p + k_pk * (a - p);
                lvl = osm::db(p + 1e-9f);
            } else {
                float s = md == 0 ? prev : v;                  /* (SMP listens to its own output) */
                m += k_ms * (s * s - m);
                lvl = 0.5f * osm::db(m + 1e-12f);
            }
            float tg = target(lvl);
            g += (tg - g) * (tg < g ? k_att : k_rel);
            float c = v * os::db_to_gain(g);
            prev = c;
            float w = c * makeup.at(f);
            if (md == 2) w = 0.5f * os::sat(2.0f * w);         /* HYP: round off what sticks out */
            float d = ramp(blend, i);
            y[i] = (v + (w - v) * d) * out.at(f);
        }
        ms = m; pk = p; gr = g; last = prev;
    }
};
OS_EFFECT(HyperComp)
