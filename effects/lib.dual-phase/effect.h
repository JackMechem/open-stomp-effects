/* Dual Phase: two six-stage phasers in one box, in the manner of the Mu-Tron Bi-Phase. Each phaser (A and B) is six
 * first-order all-pass stages, mixed half and half with what went in, which makes three deep notches that move as
 * the stages' corner sweeps. Feedback takes the last stage's output back to the first, upside down: that sharpens
 * the peaks between the notches into a vocal, resonant sweep, while the lowest lows stay as they were (fed back the
 * right way up, six stages would boost the bass and the top instead, and not move).
 *
 * The sweeps: two generators, A and B, each with its own Rate; Wave makes both a sine or a square. Like the
 * original's lamp-driven photocells, each sweep goes through a light cell that brightens fast and fades slowly (5 ms
 * up, 40 ms down), which rounds the square's edges into a lope, and the cell's response bends the sweep so it lingers
 * at the bottom. Depth sets how far the corners travel: from 110 Hz up to 5 octaves. Sync puts phaser B on
 * generator A, a half turn behind: the two sides then sweep against each other.
 *
 * Mode, as the Bi-Phase's switch:
 *   Series    the guitar goes through A and then B: twelve stages, six notches, the thick, churning sound. Left: A
 *             then B; right: A alone.
 *   Parallel  A and B side by side: left A, right B (each fed its own side of a stereo input). A mono block plays
 *             A alone, so Rate B is only heard in stereo.
 * All four phasers (A and B on each side) run all the time, so switching Mode crossfades without a click. A mono
 * block plays the left side. */
#pragma once
#include "os/osfx.h"

struct DualPhase : os::Effect<DualPhase> {
    static constexpr os::Info info = os::Info{"Dual Phase", os::Kind::Mod}.id("lib.dual-phase").author("Open Stomp")
                                         .stereo();
    static constexpr const char *MODES[2] = {"Series", "Parallel"};
    static constexpr const char *WAVES[2] = {"Sine", "Square"};
    static constexpr const char *SYNCS[2] = {"Off", "On"};
    os::Knob rate_a{"Rate A", 0.05f, 10.0f, 0.4f, os::Unit::Hz, os::Taper::Log};
    os::Knob rate_b{"Rate B", 0.05f, 10.0f, 0.25f, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.8f, os::Unit::Percent};
    os::Knob feedback{"Feedback", 0.0f, 0.9f, 0.4f, os::Unit::Percent};
    os::Knob mode{"Mode", MODES, 2, 0};
    os::Knob wave{"Wave", WAVES, 2, 0};
    os::Knob sync{"Sync", SYNCS, 2, 0};

    static constexpr float F_LO = 110.0f, OCTAVES = 5.0f;

    /* a light cell: brightens fast, fades slowly (run once per block) */
    struct Cell {
        float v = 0.0f;
        float tick(float drive, float k_up, float k_down) { v += (drive - v) * (drive > v ? k_up : k_down); return v; }
    };
    /* a generator's drive to its lamp at phase p (0..1): 0..1 */
    static float drive(float p, bool square)
    {
        if (p >= 1.0f) p -= 1.0f;
        return square ? (p < 0.5f ? 1.0f : 0.0f) : 0.5f + 0.5f * os::sin(os::two_pi * p);
    }
    /* one phaser: six all-passes with feedback, its coefficient gliding across the block */
    struct Phaser {
        os::Allpass1 st[6];
        float last = 0.0f;
        void reset() { for (os::Allpass1 &s : st) s.reset(); last = 0.0f; }
        float tick(float x, float a, float fb, float g)
        {
            float v = x - fb * last;                           /* (fed back upside down: see above) */
            for (os::Allpass1 &s : st) v = s.tick(v, a);
            last = v;
            return g * (x + v);
        }
    };

    Cell cell_a, cell_b;
    float ph_a = 0.0f, ph_b = 0.0f;
    Phaser pa, pb, pa_r, pb_r;                                 /* A and B on the left (in series), and on the right */
    os::Smooth ser;                                            /* 1 Series, 0 Parallel (glided: no click) */
    float ca0 = 0, dca = 0, cb0 = 0, dcb = 0, fb = 0, out_gain = 1.0f;
    float k_up = 0, k_down = 0;

    void init(os::Host &)
    {
        /* the cell runs once per block: its time constants in blocks of 32 */
        k_up = 1.0f - os::exp2(-1.44269504f * 32.0f / (0.005f * fs()));
        k_down = 1.0f - os::exp2(-1.44269504f * 32.0f / (0.040f * fs()));
        float c = coef(0.0f);
        ca0 = cb0 = c;
    }
    void reset()
    {
        pa.reset(); pb.reset(); pa_r.reset(); pb_r.reset();
        ser.reset();
        cell_a = Cell{}; cell_b = Cell{};
        ph_a = ph_b = 0.0f;
    }
    /* a cell's brightness to an all-pass coefficient: the corner in octaves above F_LO, bent toward the bottom */
    float coef(float cell) const
    {
        float s = cell * (0.4f + 0.6f * cell);
        return os::Allpass1::coef(F_LO * os::exp2(OCTAVES * depth * s), fs());
    }
    void block()
    {
        bool sq = wave.index() == 1, sy = sync.index() == 1;
        float nn = (float)n();
        ph_a = os::frac(ph_a + rate_a * nn / fs());
        ph_b = os::frac(ph_b + rate_b * nn / fs());
        float a = cell_a.tick(drive(ph_a, sq), k_up, k_down);
        float b = cell_b.tick(drive(sy ? ph_a + 0.5f : ph_b, sq), k_up, k_down);   /* Sync: A's, half a turn on */
        dca = (coef(a) - ca0) / nn;                            /* glide across the block from the last value */
        dcb = (coef(b) - cb0) / nn;
        fb = feedback;
        ser.to(mode.index() == 0 ? 1.0f : 0.0f);
        ser.glide(glide_k());
        /* each phaser's output: half and half, made up for what the notches take away and the peaks bring
           (level-matched, measured) */
        out_gain = 0.5f * 1.46f * (1.0f - 0.6f * fb * fb);
    }
    /* every phaser runs all the time, so Mode can crossfade: left, A (Parallel) or A then B (Series); right, B
       (Parallel) or A (Series) */
    float sample(float x)                                      /* a mono block: the left side */
    {
        ca0 += dca; cb0 += dcb;
        float g = out_gain, k = ser.at(frac());
        float ya = pa.tick(x, ca0, fb, g), yab = pb.tick(ya, cb0, fb, g);
        return ya + (yab - ya) * k;
    }
    void sample(float &l, float &r)
    {
        ca0 += dca; cb0 += dcb;
        float g = out_gain, k = ser.at(frac());
        float ya = pa.tick(l, ca0, fb, g), yab = pb.tick(ya, cb0, fb, g);
        float ra = pa_r.tick(r, ca0, fb, g), rb = pb_r.tick(r, cb0, fb, g);
        l = ya + (yab - ya) * k;
        r = rb + (ra - rb) * k;
    }
};
OS_EFFECT(DualPhase)
