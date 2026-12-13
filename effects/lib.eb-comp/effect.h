/* EB Comp: a bass compressor with a two-band mode (an EBS MultiComp): the lows and the highs are compressed apart,
 * so a loud low note doesn't pull the attack and the top down with it and the bottom stays even and solid.
 *
 *   Mode      Multiband: a Linkwitz-Riley crossover (two two-pole Butterworth sections a side, 24 dB an octave) splits
 *             the bass at 220 Hz; each band has its own level detector and gain. The lows are followed slowly
 *             (5 ms attack, 250 ms release: the gain doesn't wobble with a 41 Hz wave), the highs faster (1 ms,
 *             120 ms), and the highs' threshold sits 5 dB lower: a bass's top is quieter than its bottom, and so
 *             both are squeezed about as much and the tone stays as it was. Untouched, the two bands add up to the
 *             bass again (only its phase turned a little).
 *             Normal: one band, one detector (3 ms, 180 ms): a plain, clean compressor.
 *             Tube: one band, slower and softer (10 ms, 400 ms, a knee twice as wide), then a valve stage, a soft
 *             lopsided saturation (even harmonics) driven harder as Comp goes up: warm and thick
 *   Comp      how much: the threshold falls from -6 to -36 dBFS while the ratio rises from 1.5:1 to 6:1, on a
 *             soft knee (8 dB; Tube 16 dB). Make-up gain follows it (a table over Comp per Mode, measured on a bass
 *             recording), so the level stays put as Comp turns
 *   Gain      the output, -15 to +15 dB; at noon about as loud as the block switched off
 *
 * The detectors are peak followers in front of the gain (feed-forward), the gain computed in dB and smoothed over
 * 1 ms. Normal and Tube use the crossover too, summing its two bands again, so that a change of Mode doesn't jump in
 * phase; the valve stage fades in and out with Tube. */
#pragma once
#include "os/osfx.h"

struct EbComp : os::Effect<EbComp> {
    static constexpr os::Info info = os::Info{"EB Comp", os::Kind::Drive}.id("lib.eb-comp").author("Open Stomp");
    static constexpr const char *MODES[3] = {"Multiband", "Normal", "Tube"};
    os::Knob comp{"Comp", 0.0f, 1.0f, 0.5f};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.5f};
    os::Knob mode{"Mode", MODES, 3, 0};

    enum { MULTI, NORMAL, TUBE };
    static constexpr float XOVER = 220.0f, HIGH_OFFSET = -5.0f;
    /* make-up (dB) at Comp 0, 1/4, 1/2, 3/4, 1, per Mode (measured on a bass recording) */
    static constexpr float MAKEUP[3][5] = {{0.02f, 0.85f, 4.59f, 10.24f, 16.59f},
                                           {0.03f, 1.34f, 5.50f, 11.39f, 17.88f},
                                           {0.17f, 1.77f, 5.84f, 11.82f, 18.64f}};

    struct Band {                                              /* a peak follower and a soft-knee gain computer */
        os::Envelope env;
        float thr = 0.0f, slope = 0.0f, knee = 8.0f;
        float g = 1.0f;                                        /* the gain applied, smoothed (below) */
        float target(float x)                                  /* the gain the detector asks for */
        {
            env.tick(x);
            float over = osm::db(env.env + 1e-9f) - thr;
            float u = os::clamp(over + 0.5f * knee, 0.0f, knee);
            return os::db_to_gain(slope * (u * u * (0.5f / knee) + __builtin_fmaxf(over - 0.5f * knee, 0.0f)));
        }
    };

    os::Biquad lp1, lp2, hp1, hp2;                             /* the crossover */
    Band lo, hi;                                               /* (Normal and Tube: lo alone) */
    os::DcBlock dc;
    os::Smooth makeup, out, drive, tube;                       /* tube: the valve stage's share (glides in and
                                                                  out with a change of Mode) */
    float peak_rel = 0.0f, kg = 1.0f;                          /* kg: the gains' smoothing (1 ms), so that a moving
                                                                  knob or a change of Mode doesn't step them */
    int at = -1;
    bool primed = false;

    void init(os::Host &)
    {
        lp1.lowpass(XOVER, 0.70710678f, fs()); lp2 = lp1;
        hp1.highpass(XOVER, 0.70710678f, fs()); hp2 = hp1;
        dc.set(4.0f, fs());
        kg = 1.0f - os::exp2(-1.44269504f / (0.001f * fs()));
        peak_rel = os::exp2(-1.44269504f / (0.14f * fs()));
    }
    void reset()
    {
        lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); dc.reset();
        lo.env.env = hi.env.env = 0.0f; lo.g = hi.g = 1.0f;
        makeup.reset(); out.reset(); drive.reset(); tube.reset();
        primed = false;
    }
    void knobs_changed()
    {
        int m = mode.index();
        float c = comp, thr = os::lin(c, -6.0f, -36.0f), slope = 1.0f / os::lin(c, 1.5f, 6.0f) - 1.0f;
        lo.thr = thr; lo.slope = slope; lo.knee = m == TUBE ? 16.0f : 8.0f;
        hi.thr = thr + HIGH_OFFSET; hi.slope = slope; hi.knee = 8.0f;
        if (m != at) {
            if (m == MULTI) { lo.env.set(5.0f, 250.0f, fs()); hi.env.set(1.0f, 120.0f, fs()); }
            else if (m == NORMAL) lo.env.set(3.0f, 180.0f, fs());
            else lo.env.set(10.0f, 400.0f, fs());
            at = m;
        }
        float t[5];
        for (int i = 0; i < 5; i++) t[i] = MAKEUP[m][i];
        makeup.to(os::db_to_gain(os::table(t, c)));
        out.to(os::db_to_gain(os::lin(gain, -15.0f, 15.0f)));
        drive.to(os::lin(c, 1.2f, 3.0f));
        tube.to(m == TUBE ? 1.0f : 0.0f);
    }
    void block() { makeup.glide(glide_k()); out.glide(glide_k()); drive.glide(glide_k()); tube.glide(glide_k()); }
    /* the valve stage: soft and lopsided, back to unity for small signals */
    static float valve(float x, float d) { return os::asym_clip(d * x, 0.5f, 0.35f, 0.85f) / d; }
    void run(const float *x, float *y, int n)
    {
        if (!primed) {                                         /* start at the playing level, not at silence */
            float p = 0.0f;
            for (int i = 0; i < n; i++) { float a = os::abs(x[i]); p = a > p ? a : p * peak_rel; }
            lo.env.env = p; hi.env.env = 0.3f * p;
            lo.g = lo.target(0.0f); hi.g = hi.target(0.0f);
            primed = true;
        }
        int m = mode.index();
        const float k = kg;
        for (int i = 0; i < n; i++) {
            float f = frac(i), l = lp2.tick(lp1.tick(x[i])), h = hp2.tick(hp1.tick(x[i])), tl, th;
            if (m == MULTI) { tl = lo.target(l); th = hi.target(h); }
            else { tl = th = lo.target(l + h); hi.env.tick(h); }   /* one band: both get the same gain (the highs'
                                                                      detector kept going, for Multiband) */
            lo.g += (tl - lo.g) * k;
            hi.g += (th - hi.g) * k;
            float v = (l * lo.g + h * hi.g) * makeup.at(f);
            float t = tube.at(f);
            if (t > 0.0f) v += (valve(v, drive.at(f)) - v) * t;
            v = dc.tick(v);                                    /* (the valve's lopsidedness makes DC) */
            y[i] = v * out.at(f);
        }
    }
};
OS_EFFECT(EbComp)
