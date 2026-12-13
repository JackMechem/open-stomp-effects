/* LMB3: a bass limiter with an enhancer (a Boss LMB-3 Bass Limiter Enhancer): the limiter evens out the peaks of a
 * hard-played bass, the enhancer then lifts its attack and its top again, so that a limited bass stays clear and
 * punchy in a mix instead of going dull.
 *
 *   limiter    a peak follower (instant attack, 150 ms release: a limiter must not chop a 41 Hz wave into pieces)
 *              into a gain computer in dB, soft-kneed over 4 dB, its gain smoothed over 0.3 ms. The signal itself
 *              is delayed 1 ms (look-ahead), so the gain is already down when a pluck's first peak arrives: no
 *              overshoot, even with a lot of make-up gain
 *   Threshold  where it starts, -40 to 0 dBFS
 *   Ratio      1:1 (nothing) to 20:1 (a brick wall)
 *              Make-up gain follows Threshold and Ratio (a table over the two, measured on a bass recording), so
 *              the level stays put as they turn
 *   enhancer   the limited signal's highs (a two-pole high-pass at 800 Hz) are added back, a little saturated
 *              (harmonics: presence and string definition) and lifted further while a note starts: a fast and a
 *              slow follower of the highs, the fast one ahead at each pluck, push the highs up by as much as
 *              10 dB for the first few milliseconds of every note (the attack, the click of the string)
 *   Enhance    how much of it: nothing at 0; at 100 % about +8 dB of top end and a pronounced attack
 *   Level      the output, -15 to +15 dB; at noon about as loud as the block switched off */
#pragma once
#include "os/osfx.h"

struct Lmb3 : os::Effect<Lmb3> {
    static constexpr os::Info info = os::Info{"LMB3", os::Kind::Drive}.id("lib.lmb3").author("Open Stomp");
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob enhance{"Enhance", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob threshold{"Threshold", -40.0f, 0.0f, -14.0f, os::Unit::dB};
    os::Knob ratio{"Ratio", 1.0f, 20.0f, 4.0f, os::Unit::Ratio, os::Taper::Log};

    static constexpr float KNEE = 4.0f;
    /* make-up (dB) at Threshold -40, -30, -20, -10, 0 (rows) and Ratio 1, 2.1, 4.5, 9.5, 20 (columns: the knob's
     * travel in even steps), measured on a bass recording */
    static constexpr float MAKEUP[5][5] = {{0.0f, 14.68f, 20.94f, 23.66f, 24.87f},
                                           {0.0f, 9.44f, 13.35f, 15.04f, 15.79f},
                                           {0.0f, 4.32f, 5.97f, 6.65f, 6.96f},
                                           {0.0f, 0.55f, 0.77f, 0.88f, 0.92f},
                                           {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};

    static constexpr int AHEAD = 48;                           /* the look-ahead, in samples (1 ms) */
    os::Ring ahead;
    os::Envelope env, fast, slow;
    os::Biquad hp1, hp2;
    os::Smooth makeup, out, enh;
    float thr = 0.0f, slope = 0.0f, g = 1.0f, kg = 1.0f, peak_rel = 0.0f;
    bool primed = false;

    void init(os::Host &h)
    {
        ahead.init(h, AHEAD + 2);
        env.set(0.001f, 150.0f, fs());                         /* (instant) */
        fast.set(0.5f, 20.0f, fs());
        slow.set(20.0f, 120.0f, fs());
        hp1.highpass(800.0f, 0.70710678f, fs()); hp2 = hp1;
        kg = 1.0f - os::exp2(-1.44269504f / (0.0003f * fs()));
        peak_rel = os::exp2(-1.44269504f / (0.14f * fs()));
    }
    void reset()
    {
        ahead.clear();
        env.env = fast.env = slow.env = 0.0f;
        hp1.reset(); hp2.reset();
        makeup.reset(); out.reset(); enh.reset();
        g = 1.0f;
        primed = false;
    }
    /* 2-D table: t[row][col] at u, v in 0..1 */
    static float table2(const float (&t)[5][5], float u, float v)
    {
        u = os::clamp(u, 0.0f, 1.0f) * 4.0f; v = os::clamp(v, 0.0f, 1.0f) * 4.0f;
        int i = (int)u, j = (int)v;
        if (i > 3) i = 3;
        if (j > 3) j = 3;
        float a = u - (float)i, b = v - (float)j;
        float top = t[i][j] + (t[i][j + 1] - t[i][j]) * b, bot = t[i + 1][j] + (t[i + 1][j + 1] - t[i + 1][j]) * b;
        return top + (bot - top) * a;
    }
    void knobs_changed()
    {
        thr = threshold;
        slope = 1.0f / ratio - 1.0f;
        float rp = os::log2(ratio) * (1.0f / 4.32192809f);    /* the Ratio knob's position, 0..1 */
        makeup.to(os::db_to_gain(table2(MAKEUP, (thr + 40.0f) * (1.0f / 40.0f), rp)));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
        enh.to(enhance);
    }
    void block() { makeup.glide(glide_k()); out.glide(glide_k()); enh.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        if (!primed) {                                         /* start at the playing level, not at silence */
            float p = 0.0f;
            for (int i = 0; i < n; i++) { float a = os::abs(x[i]); p = a > p ? a : p * peak_rel; }
            env.env = p;
            primed = true;
        }
        for (int i = 0; i < n; i++) {
            float f = frac(i);
            /* the limiter */
            env.tick(x[i]);
            float over = osm::db(env.env + 1e-9f) - thr;
            float u = os::clamp(over + 0.5f * KNEE, 0.0f, KNEE);
            float t = os::db_to_gain(slope * (u * u * (0.5f / KNEE) + __builtin_fmaxf(over - 0.5f * KNEE, 0.0f)));
            g += (t - g) * kg;
            float v = ahead.at(AHEAD) * g;
            ahead.push(x[i]);
            /* the enhancer: the highs, saturated a little, lifted while a note starts */
            float h = hp2.tick(hp1.tick(v));
            float ef = fast.tick(h), es = slow.tick(h);
            float lift = os::clamp((ef - es) / (es + 1e-4f), 0.0f, 2.2f);   /* 0 .. 2.2: up to +10 dB */
            float e = 1.4f * os::sat(1.5f * h) * (1.0f / 1.5f) * (1.0f + lift);
            y[i] = (v + e * enh.at(f)) * makeup.at(f) * out.at(f);
        }
    }
};
OS_EFFECT(Lmb3)
