/* Cali Comp: a studio FET compressor in a pedal (a Cali76, after the 1176): very fast, punchy and a little gritty when
 * pushed, with the clean signal blended back in for parallel compression.
 *
 *   In        the gain into the compressor, -12 to +18 dB. As on the 1176 the threshold is fixed (-18 dBFS): more In
 *             means more compression
 *   Ratio     4:1, 8:1, 12:1 or 20:1, each with a soft knee 6 dB wide. All: every ratio button pressed at once
 *             (the 1176's famous trick): about 20:1, but past 6 dB over the threshold the gain keeps falling (louder
 *             in, quieter out), the attack and release come in faster and the FET distorts more: a pumping, explosive
 *             sound
 *   Attack    0.02 to 0.8 ms (20 to 800 us, the 1176's range): how fast it clamps down on a pick
 *   Release   50 to 1,100 ms: how fast it lets go
 *   the FET   the gain-reduction transistor adds a little even-harmonic grit, in proportion to how hard it works
 *   Out       the compressed side's level, -15 to +15 dB; at noon about as loud as the block switched off, whatever
 *             In and Ratio are (a table measured on the test recording)
 *   Dry       the clean signal mixed back in, 0 to 100 %: at 50 % the compressed and clean sides equally
 *
 * The level detector is a peak follower in front of the gain (feed-forward), its ballistics the 1176's. */
#pragma once
#include "os/osfx.h"

struct CaliComp : os::Effect<CaliComp> {
    static constexpr os::Info info = os::Info{"Cali Comp", os::Kind::Drive}.id("lib.cali-comp").author("Open Stomp");
    static constexpr const char *RATIOS[5] = {"4:1", "8:1", "12:1", "20:1", "All"};
    os::Knob in{"In", 0.0f, 1.0f, 0.5f};
    os::Knob out{"Out", 0.0f, 1.0f, 0.5f};
    os::Knob ratio{"Ratio", RATIOS, 5, 0};
    os::Knob attack{"Attack", 0.02f, 0.8f, 0.2f, os::Unit::None, os::Taper::Log};
    os::Knob release{"Release", 50.0f, 1100.0f, 250.0f, os::Unit::ms, os::Taper::Log};
    os::Knob dry{"Dry", 0.0f, 1.0f, 0.0f, os::Unit::Percent};

    static constexpr float THRESHOLD = -18.0f, KNEE = 6.0f;
    static constexpr float SLOPE[5] = {1.0f / 4.0f - 1.0f, 1.0f / 8.0f - 1.0f, 1.0f / 12.0f - 1.0f, 1.0f / 20.0f - 1.0f,
                                       1.0f / 20.0f - 1.0f};
    /* dB to add at In 0, 1/4, 1/2, 3/4, 1 (per Ratio), so that Out at noon matches the block switched off */
    static constexpr float LOUDNESS[5][5] = {{12.00f, 5.43f, 1.98f, 0.05f, -1.83f},
                                             {12.00f, 5.56f, 2.69f, 1.67f, 0.73f},
                                             {12.00f, 5.60f, 2.92f, 2.20f, 1.57f},
                                             {12.00f, 5.64f, 3.10f, 2.62f, 2.24f},
                                             {12.00f, 5.66f, 3.39f, 4.50f, 6.37f}};

    os::Envelope env;
    os::DcBlock dc;
    os::Smooth drive, level, slope, beyond;                   /* (the ratio's glide too: a switch doesn't click) */
    float grit = 0.0f;
    bool primed = false;
    float peak_rel = 0.0f;

    void init(os::Host &) { peak_rel = os::exp2(-1.44269504f / (0.14f * fs())); }
    void knobs_changed()
    {
        int r = ratio.index();
        bool all = r == 4;
        slope.to(SLOPE[r]);
        beyond.to(all ? 0.3f : 0.0f);                          /* All: past 6 dB over, the gain keeps falling */
        grit = all ? 0.012f : 0.004f;                          /* the FET's even harmonics, per dB of reduction */
        env.set(attack * (all ? 0.5f : 1.0f), release * (all ? 0.6f : 1.0f), fs());
        drive.to(os::db_to_gain(os::lin(in, -12.0f, 18.0f)));
        float table[5];
        for (int i = 0; i < 5; i++) table[i] = LOUDNESS[r][i];
        level.to(os::db_to_gain(os::lin(out, -15.0f, 15.0f) + os::table(table, in)));
    }
    void block()
    {
        drive.glide(glide_k()); level.glide(glide_k()); slope.glide(glide_k()); beyond.glide(glide_k());
    }
    static float reduction_db(float over, float sl, float past)   /* (<= 0; sl: the ratio's slope) */
    {
        float u = os::clamp(over + 0.5f * KNEE, 0.0f, KNEE);
        float r = sl * (u * u * (0.5f / KNEE) + __builtin_fmaxf(over - 0.5f * KNEE, 0.0f));
        return r - past * __builtin_fmaxf(over - 6.0f, 0.0f);
    }
    void run(const float *x, float *y, int n)
    {
        if (!primed) {                                         /* start at the playing level, not at silence */
            float p = 0.0f;
            for (int i = 0; i < n; i++) { float a = os::abs(x[i] * drive.cur); p = a > p ? a : p * peak_rel; }
            env.env = p;
            primed = true;
        }
        for (int i = 0; i < n; i++) {
            float f = frac(i), d = ramp(dry, i);
            float v = x[i] * drive.at(f);
            float e = env.tick(v);
            float gr = reduction_db(osm::db(e + 1e-9f) - THRESHOLD, slope.at(f), beyond.at(f));
            float c = v * os::db_to_gain(gr);
            c = dc.tick(c + grit * -gr * c * c);               /* (the FET: more grit the harder it works) */
            float w = c * level.at(f);
            y[i] = w + (x[i] - w) * d;
        }
    }
};
OS_EFFECT(CaliComp)
