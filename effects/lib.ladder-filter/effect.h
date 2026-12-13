/* Ladder Filter: a four-pole transistor ladder low-pass, the warm, squelchy filter of the classic synthesizers, with
 * the guitar's envelope and an LFO moving its cutoff. Here:
 *
 *   Drive      the level into the ladder (0 to +24 dB): the ladder's input transistors round it off (a tanh-like
 *              curve on the input and the resonance feedback together), so more Drive is thicker and grittier;
 *              the output is turned down to match, so the loudness stays about the same
 *   the ladder four one-pole low-passes in a row (zero-delay feedback form, solved exactly each sample, so it stays
 *              in tune and stable at any cutoff) with the fourth one's output fed back, inverted, to the input:
 *              Resonance 0 to 100 % is a feedback of 0 to 3.9 (4 would whistle by itself). As on the original,
 *              resonance thins the low end; the output is made up from a table measured at the default Cutoff,
 *              so the loudness stays about the same
 *   Mode       4-Pole (24 dB an octave) or 2-Pole (12 dB, taken from the second stage: brighter, more vocal)
 *   Cutoff     20 Hz to 12 kHz, where the filter sits with no modulation
 *   Env Amount the guitar's level (a follower, 4 ms up, 150 ms down, in dB from -48 dBFS) opens the cutoff by up
 *              to 4 octaves: each pick sweeps it up and the note's decay brings it back
 *   LFO Rate, LFO Amount   a sine moves the cutoff up and down by up to 2 octaves each way, 0.05 to 20 Hz
 *   Mix        the filter against the dry guitar
 *
 * The cutoff is worked out at each block's edges and glides across it. Stereo: each side has its own ladder, the
 * right one's LFO a quarter turn on from the left's, so the sweep moves across; the envelope follows the two sides'
 * mix. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct LadderFilter : os::Effect<LadderFilter> {
    static constexpr os::Info info = os::Info{"Ladder Filter", os::Kind::Mod}.id("lib.ladder-filter").author("Open Stomp")
                                         .stereo();
    os::Knob cutoff{"Cutoff", 20.0f, 12000.0f, 600.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob resonance{"Resonance", 0.0f, 1.0f, 0.55f, os::Unit::Percent};
    os::Knob env_amt{"Env Amount", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob lfo_rate{"LFO Rate", 0.05f, 20.0f, 0.5f, os::Unit::Hz, os::Taper::Log};
    os::Knob lfo_amt{"LFO Amount", 0.0f, 1.0f, 0.2f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    static constexpr const char *MODES[2] = {"4-Pole", "2-Pole"};
    os::Knob mode{"Mode", MODES, 2, 0};

    /* make-up (dB) at Resonance 0, 1/4 .. 1 and at Drive 0, 1/4 .. 1 (measured on tools/test_signal.py's recording,
     * at the other knobs' defaults) */
    static constexpr float RES_LOUDNESS[5] = {3.3f, 5.9f, 7.0f, 6.5f, 2.4f};
    static constexpr float DRIVE_LOUDNESS[5] = {0.0f, 0.3f, 1.0f, 2.3f, 4.4f};

    struct Ladder {
        float s[4] = {};
        void reset() { s[0] = s[1] = s[2] = s[3] = 0.0f; }
        /* one sample: G = g / (1 + g) of each stage, k the feedback; returns the 4th (or the 2nd) stage */
        float tick(float x, float G, float k, bool two)
        {
            float b = 1.0f - G;                                /* (each stage: y = G x + b s) */
            float S = b * (G * (G * (G * s[0] + s[1]) + s[2]) + s[3]);
            float G4 = G * G * G * G;
            float y4 = (G4 * x + S) / (1.0f + k * G4);         /* the loop, solved */
            float u = os::sat(x - k * y4);                     /* the input transistors */
            float y1 = stage(0, u, G), y2 = stage(1, y1, G), y3 = stage(2, y2, G), y = stage(3, y3, G);
            return two ? y2 : y;
        }
        float stage(int i, float x, float G) { float v = (x - s[i]) * G, y = v + s[i]; s[i] = y + v; return y; }
    };

    Ladder left, right;
    os::Lfo lfo, lfo_r;
    os::Envelope env;
    os::Smooth wet, dry, pre;
    float k = 0, g0 = 0, dg = 0, g0r = 0, dgr = 0, ph0 = 0;
    bool two = false, right_due = false;

    void init(os::Host &) { env.set(4.0f, 150.0f, fs()); }
    void reset() { left.reset(); right.reset(); env.env = 0.0f; wet.reset(); dry.reset(); pre.reset(); }
    void knobs_changed()
    {
        k = 3.9f * resonance;
        two = mode.index() == 1;
        float p = os::db_to_gain(24.0f * drive);
        pre.to(p);
        /* out: undo the drive, and make up what the filter and the curve take */
        wet.to(mix / p * os::db_to_gain(os::table(RES_LOUDNESS, resonance) + os::table(DRIVE_LOUDNESS, drive)));
        dry.to(1.0f - mix);
    }
    float g_at(float lfo_now, float e) const                   /* the stages' G for this modulation */
    {
        float oct = 4.0f * env_amt * e + 2.0f * lfo_amt * lfo_now;
        float fc = os::clamp(cutoff * os::exp2(oct), 20.0f, 18000.0f);
        float g = os::tan(os::pi * fc / fs());
        return g / (1.0f + g);
    }
    float env_pos() const { return os::clamp((os::gain_to_db(env.env + 1e-6f) + 48.0f) * (1.0f / 36.0f), 0.0f, 1.0f); }
    void block()
    {
        wet.glide(glide_k()); dry.glide(glide_k()); pre.glide(glide_k());
        float e = env_pos();                                   /* (the envelope as the last block left it) */
        ph0 = lfo.ph;
        lfo.block(lfo_rate, n(), fs());
        g0 = g_at(lfo.a, e);
        dg = (g_at(lfo.a + lfo.d * (float)n(), e) - g0) * (1.0f / (float)n());
        right_due = true;
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float f = frac(), G = g0 + dg * (f * (float)n());
        env.tick(x);
        float y = left.tick(x * pre.at(f), G, k, two);
        return x * dry.at(f) + y * wet.at(f);
    }
    void sample(float &l, float &r)
    {
        if (right_due) {                                       /* the right LFO: a quarter turn on */
            float q = ph0 + 0.25f;
            lfo_r.ph = q >= 1.0f ? q - 1.0f : q;
            lfo_r.block(lfo_rate, n(), fs());
            float e = env_pos();
            g0r = g_at(lfo_r.a, e);
            dgr = (g_at(lfo_r.a + lfo_r.d * (float)n(), e) - g0r) * (1.0f / (float)n());
            right_due = false;
        }
        float f = frac(), i = f * (float)n(), p = pre.at(f), w = wet.at(f), d = dry.at(f);
        env.tick(0.5f * (l + r));
        float yl = left.tick(l * p, g0 + dg * i, k, two), yr = right.tick(r * p, g0r + dgr * i, k, two);
        l = l * d + yl * w;
        r = r * d + yr * w;
    }
};
OS_EFFECT(LadderFilter)
