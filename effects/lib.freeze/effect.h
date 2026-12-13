/* Freeze: holds a note for ever, as a smooth drone to play over, in the manner of the EHX Freeze and the Superego's
 * auto mode: no footswitch needed, each new note picked hard enough is caught and held, and the drone before it
 * fades out as the new one fades in.
 *
 * How it holds a note: 40 ms after the pick (past its attack) it records 267 ms of it. It then looks for the loop
 * length, between 150 and 250 ms, at which the recording repeats itself best: the first 17 ms of it against every
 * later stretch, coarsely on a copy at 3 kHz, then to the sample at full rate (spread over about 50 blocks, 35 ms).
 * That length is a whole number of the note's periods (of a chord's, as near as it gets), so the loop plays it back
 * at its own pitch and joins with a 17 ms crossfade between two stretches that match: no loop point to hear. A
 * guitar note fades a little even in 250 ms; a gain that rises along the loop by as much makes the drone steady.
 * There are two recordings: a new note goes into the one not playing, and the two crossfade over Speed.
 *
 * A new note: the playing level (a fast peak follower) is above Sensitivity and more than twice a slower follower,
 * as with an auto swell. Until its drone starts (about 340 ms on) no other note is caught.
 *
 *   Sensitivity  how soft a pick still catches a new note (-20 .. -60 dBFS)
 *   Hold         how long a drone lasts: it fades away in 1 .. 60 s, and at the top it lasts for ever
 *   Speed        how fast a new drone fades in and the old one out, 20 ms .. 3 s
 *   Mix          the drone's level: 100 % is about as loud as the note it caught (the dry signal always passes)
 *
 * It plays the dry signal itself (not a ring-out effect: switched off, the drone stops, as on the pedals). Stereo:
 * the right side plays the same loop half a loop on, so the two sides differ but agree in pitch; a stereo input's
 * two sides pass apart (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

struct Freeze : os::Effect<Freeze> {
    static constexpr os::Info info = os::Info{"Freeze", os::Kind::Reverb}.id("lib.freeze").author("Open Stomp").stereo();
    os::Knob sens{"Sensitivity", 0.0f, 1.0f, 0.5f};
    os::Knob hold{"Hold", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob speed{"Speed", 20.0f, 3000.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.5f, os::Unit::Percent};

    static constexpr int XF = 800;                                      /* the crossfade at the loop's join: 17 ms */
    static constexpr int LMIN = 7200, LMAX = 12000;                     /* the loop: 150 .. 250 ms */
    static constexpr int CAP = LMAX + XF;                               /* what is recorded */
    static constexpr int DEC = 16, DN = CAP / DEC, DW = XF / DEC;       /* the 3 kHz copy, and the stretch compared */
    static constexpr int WAIT = 1920, QUICK = 960;                      /* 40 ms past the pick; a fast fade, 20 ms */
    static constexpr int LEVEL = 2400;                                  /* 50 ms: the loop's level at each end */

    struct Drone {
        float *x = nullptr;                                             /* the recording, CAP samples */
        int len = 0;                                                    /* the loop's length; 0: silent */
        int p[2] = {};                                                  /* where the left and right are playing */
        float g[2] = {1, 1};                                            /* their gains along the loop */
        float q = 1.0f;                                                 /* the gain's rise per sample */
        float level = 0.0f, step = 0.0f, held = 1.0f;                   /* the crossfade; Hold's fade */
    };
    Drone d[2];
    float *dec = nullptr;                                               /* the 3 kHz copy of the recording */
    int playing = 0;                                                    /* the drone fading in last */
    enum Stage : uint8_t { Listen, Wait, Record, Coarse, Fine, Ready };
    Stage stage = Listen;
    int count = 0, best = 0, centre = 0;                                /* the stage's progress; the best length yet */
    float best_cost = 0.0f;
    os::Envelope fast, slow;
    os::HighPass1 low_cut;
    os::LowPass1 aa1, aa2;                                              /* (before the 3 kHz copy) */
    float thr = 0.01f, fade = 0.0f, keep = 1.0f;

    void init(os::Host &h)
    {
        d[0].x = h.alloc(CAP);
        d[1].x = h.alloc(CAP);
        dec = h.alloc(DN);
        fast.set(0.3f, 30.0f, fs());
        slow.set(20.0f, 300.0f, fs());
        low_cut.set(30.0f, fs());
        aa1.set(1000.0f, fs());
        aa2.set(1000.0f, fs());
    }
    void reset()
    {
        for (int i = 0; i < 2; i++) { float *x = d[i].x; d[i] = Drone{}; d[i].x = x; }
        stage = Listen;
        fast.env = slow.env = 0.0f;
        low_cut.reset();
        aa1.reset();
        aa2.reset();
    }
    void knobs_changed()
    {
        thr = os::db_to_gain(os::lin(sens, -20.0f, -60.0f));
        fade = 1000.0f / (speed * fs());
        float t60 = os::exp2(5.9068906f * hold);                       /* 1 .. 60 s */
        keep = hold >= 0.999f ? 1.0f : os::exp2(-9.965784f / (t60 * fs()));   /* -60 dB in t60 */
    }

    /* ---- finding the loop: a few candidates a block -------------------------------------------------------- */
    void block()
    {
        if (stage == Coarse) {                                          /* lengths LMIN .. LMAX in steps of 16 */
            const float *c = dec;
            for (int n = 0; n < 12 && stage == Coarse; n++) {
                int k = LMIN / DEC + count;
                float e = 0.0f;
                for (int i = 0; i < DW; i++) { float v = c[i] - c[i + k]; e += v * v; }
                if (count == 0 || e < best_cost) { best_cost = e; best = k * DEC; }
                if (k * DEC >= LMAX) { stage = Fine; count = 0; centre = best; best_cost = -1.0f; }
                else count++;
            }
        } else if (stage == Ready) {                                    /* (a block of its own: it measures levels) */
            begin_drone();
        } else if (stage == Fine) {                                     /* the best, +- 24 samples, at full rate */
            const float *x = d[playing ^ 1].x;
            for (int n = 0; n < 2 && stage == Fine; n++) {
                int L = centre - 24 + count;
                if (L >= LMIN && L <= LMAX) {
                    float e = 0.0f;
                    for (int i = 0; i < XF; i += 2) { float v = x[i] - x[i + L]; e += v * v; }
                    if (best_cost < 0.0f || e < best_cost) { best_cost = e; best = L; }
                }
                if (++count > 48) stage = Ready;
            }
        }
    }
    /* the loop found: set the new drone going, the old one fading */
    void begin_drone()
    {
        int t = playing ^ 1;
        Drone &n = d[t];
        n.len = best;
        float r0 = 0.0f, r1 = 0.0f;                                     /* its level at each end */
        for (int i = 0; i < LEVEL; i += 8) { r0 += n.x[XF + i] * n.x[XF + i]; r1 += n.x[n.len - LEVEL + i] * n.x[n.len - LEVEL + i]; }
        float ratio = os::clamp(os::sqrt((r0 + 1e-12f) / (r1 + 1e-12f)), 0.5f, 2.0f);
        n.q = os::exp2(os::log2(ratio) / (float)(n.len - XF));
        n.p[0] = XF;
        n.p[1] = XF + n.len / 2;
        n.g[0] = 1.0f;
        n.g[1] = os::exp2(os::log2(ratio) * (float)(n.len / 2) / (float)(n.len - XF));
        n.level = 0.0f;
        n.step = fade;
        n.held = 1.0f;
        d[playing].step = -fade;
        playing = t;
        stage = Listen;
    }

    /* ---- per sample ------------------------------------------------------------------------------------------ */
    void watch(float x)                                                 /* the detector and the recording */
    {
        float f = fast.tick(x), s = slow.tick(x), c = low_cut.tick(x), a = aa2.tick(aa1.tick(c));
        if (stage == Listen) {
            if (f > thr && f > 2.0f * s) {                              /* a new note: into the other recording */
                Drone &t = d[playing ^ 1];
                if (t.level > 0.0f) t.step = -t.level / (float)QUICK;   /* (still sounding: out fast) */
                stage = Wait;
                count = WAIT;
            }
            return;
        }
        if (stage == Wait) {
            if (--count <= 0) { stage = Record; count = 0; d[playing ^ 1].len = 0; }
            return;
        }
        if (stage == Record) {
            d[playing ^ 1].x[count] = c;
            if ((count & (DEC - 1)) == 0) dec[count / DEC] = a;
            if (++count >= CAP) { stage = Coarse; count = 0; }
        }
    }
    float play(Drone &n, int s)                                         /* one side of a drone, one sample */
    {
        int p = n.p[s];
        float g = n.g[s], y;
        if (p < n.len) {
            y = n.x[p] * g;
        } else {                                                        /* the join: out of the end, into the start */
            float w = (float)(p - n.len) * (1.0f / (float)XF);
            y = n.x[p] * g * (1.0f - w) + n.x[p - n.len] * w;
        }
        g *= n.q;
        if (++p >= n.len + XF) { p = XF; g = 1.0f; }
        n.p[s] = p;
        n.g[s] = g;
        return y;
    }
    void glide(Drone &n)                                                /* its crossfade and Hold, one sample */
    {
        float a = n.level + n.step;
        if (a >= 1.0f) { a = 1.0f; n.step = 0.0f; }
        if (a <= 0.0f) { a = 0.0f; n.step = 0.0f; n.len = 0; }        /* faded out: silent */
        n.level = a;
        n.held *= keep;
    }
    float gain(const Drone &n) const { return n.level * (2.0f - n.level) * n.held; }   /* (about equal power) */
    float sample(float x)
    {
        float m = ramp(mix), y = 0.0f;
        watch(x);
        for (int i = 0; i < 2; i++) {
            Drone &n = d[i];
            if (!n.len) continue;
            y += play(n, 0) * gain(n);
            glide(n);
        }
        return x + y * m;
    }
    void sample(float &left, float &right)
    {
        float m = ramp(mix), l = 0.0f, r = 0.0f;
        watch(0.5f * (left + right));
        for (int i = 0; i < 2; i++) {
            Drone &n = d[i];
            if (!n.len) continue;
            float k = gain(n);
            l += play(n, 0) * k;
            r += play(n, 1) * k;
            glide(n);
        }
        left += l * m;
        right += r * m;
    }
};
OS_EFFECT(Freeze)
