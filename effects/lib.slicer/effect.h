/* Slicer: chops the sound into rhythms, in the manner of the Boss SL-2 Slicer. A pattern is one bar of sixteen
 * 16th-note steps, each off, half or full level; the sound is gated on and off step by step, so a held chord comes
 * out as a rhythm part.
 *
 * Each step that is on opens the gate for Duty of the step (10 .. 100 %: short stabs to legato), rising over Attack
 * (0.5 .. 40 ms: from a hard chop to a soft pulse) and closing over 2 ms. Depth sets how far the gate closes
 * between (100 %: to silence). Sync: Tempo plays the steps at the pedal's tempo (tap or MIDI clock); Own at Tempo,
 * in beats per minute. The pattern starts from its first step when the block is switched on.
 *
 * Chopping takes level away, more the sparser the pattern: the output is made up for the pattern's average level
 * (at most +6 dB), so switching the Slicer on keeps the playing about as loud.
 *
 * Stereo: Stereo Same chops both sides alike (a stereo input's two sides stay apart); Shifted plays the right side's
 * pattern a 16th later, so the steps bounce between the sides. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct Slicer : os::Effect<Slicer> {
    static constexpr os::Info info = os::Info{"Slicer", os::Kind::Mod}.id("lib.slicer").author("Open Stomp")
                                         .stereo();
    static constexpr int PATTERNS = 10;
    static constexpr const char *NAMES[PATTERNS] = {"16ths", "8ths", "Accents", "Gallop", "Reverse Gallop",
                                                    "Tresillo", "Clave", "Offbeat", "Stutter", "Broken"};
    /* the patterns: per 16th step, 0 off, 1 half level, 2 full */
    static constexpr uint8_t STEPS[PATTERNS][16] = {
        {2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},          /* 16ths */
        {2, 0, 2, 0, 2, 0, 2, 0, 2, 0, 2, 0, 2, 0, 2, 0},          /* 8ths */
        {2, 1, 1, 1, 2, 1, 1, 1, 2, 1, 1, 1, 2, 1, 1, 1},          /* Accents: the beat loud, the 16ths between soft */
        {2, 0, 2, 2, 2, 0, 2, 2, 2, 0, 2, 2, 2, 0, 2, 2},          /* Gallop: an 8th and two 16ths */
        {2, 2, 2, 0, 2, 2, 2, 0, 2, 2, 2, 0, 2, 2, 2, 0},          /* Reverse Gallop: two 16ths and an 8th */
        {2, 0, 0, 2, 0, 0, 2, 0, 2, 0, 0, 2, 0, 0, 2, 0},          /* Tresillo: 3 + 3 + 2, twice */
        {2, 0, 0, 2, 0, 0, 2, 0, 0, 0, 2, 0, 2, 0, 0, 0},          /* Clave: son clave, 3-2 */
        {1, 0, 2, 0, 1, 0, 2, 0, 1, 0, 2, 0, 1, 0, 2, 2},          /* Offbeat: the "and"s loud */
        {2, 2, 2, 2, 2, 2, 0, 0, 2, 0, 2, 0, 2, 0, 0, 0},          /* Stutter */
        {2, 2, 0, 2, 0, 2, 2, 0, 2, 0, 2, 2, 0, 2, 0, 1},          /* Broken */
    };
    static constexpr const char *SYNCS[2] = {"Tempo", "Own"};
    static constexpr const char *STEREO[2] = {"Same", "Shifted"};
    os::Knob pattern{"Pattern", NAMES, PATTERNS, 0};
    os::Knob sync{"Sync", SYNCS, 2, 0};
    os::Knob tempo{"Tempo", 40.0f, 240.0f, 120.0f};
    os::Knob depth{"Depth", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob attack{"Attack", 0.5f, 40.0f, 2.0f, os::Unit::ms, os::Taper::Log};
    os::Knob duty{"Duty", 0.1f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob stereo{"Stereo", STEREO, 2, 0};

    float pos = 0.0f, inc = 0.0f;                              /* where in the bar (in steps, 0..16), step per sample */
    float env_l = 0.0f, env_r = 0.0f, k_up = 1.0f, k_down = 1.0f;
    float duty_ = 0.5f;
    os::Smooth floor_, makeup;                                 /* (glided: moving Depth doesn't step the level) */
    const uint8_t *pat = STEPS[0];
    int shift = 0;

    void init(os::Host &) { k_down = 1.0f - os::exp2(-1.44269504f / (0.002f * fs())); }
    void reset() { pos = 0.0f; env_l = env_r = 0.0f; floor_.reset(); makeup.reset(); }
    void knobs_changed()
    {
        k_up = 1.0f - os::exp2(-1.44269504f / (attack * 0.001f * fs()));
        pat = STEPS[pattern.index()];
        float d = depth, lo = 1.0f - d;
        duty_ = duty;
        /* the pattern's mean square gain, roughly: an on step is open for Duty of it, closed (at the floor) the rest */
        float p = 0.0f, fl = lo * lo;
        for (int i = 0; i < 16; i++) {
            float v = lo + d * 0.5f * (float)pat[i];
            p += pat[i] ? duty_ * v * v + (1.0f - duty_) * fl : fl;
        }
        p *= 1.0f / 16.0f;
        floor_.to(lo);
        makeup.to(p > 0.25f ? 1.0f / os::sqrt(p) : 2.0f);
    }
    void block()
    {
        float bpm_now = sync.index() == 0 ? bpm() : (float)tempo;
        inc = bpm_now * (4.0f / 60.0f) / fs();                 /* 16ths per sample */
        shift = stereo.index() == 1 ? 15 : 0;                  /* Shifted: the right's step i is the left's i - 1 */
        floor_.glide(glide_k());
        makeup.glide(glide_k());
    }
    /* the gate's target at step s (0..15) and the share f (0..1) of the way through it */
    float target(int s, float f) const
    {
        int v = pat[s];
        return v && f < duty_ ? 0.5f * (float)v : 0.0f;
    }
    /* one sample's gains */
    void gates(float &gl, float &gr)
    {
        pos += inc;
        if (pos >= 16.0f) pos -= 16.0f;
        int s = (int)pos;
        float f = pos - (float)s;
        float tl = target(s, f), tr = target((s + shift) & 15, f);
        env_l += (tl - env_l) * (tl > env_l ? k_up : k_down);
        env_r += (tr - env_r) * (tr > env_r ? k_up : k_down);
        float fr = frac(), lo = floor_.at(fr), m = makeup.at(fr), d = 1.0f - lo;
        gl = m * (lo + d * env_l);
        gr = m * (lo + d * env_r);
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float gl, gr;
        gates(gl, gr);
        return x * gl;
    }
    void sample(float &l, float &r)
    {
        float gl, gr;
        gates(gl, gr);
        l *= gl;
        r *= gr;
    }
};
OS_EFFECT(Slicer)
