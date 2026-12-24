/* Pitch Pedal: a whammy. An expression pedal (or the Pedal knob) bends the pitch between two settings, Heel and Toe,
 * up to two octaves either way, on single notes and chords. The shifting is the SDK's PolyShift (os/pitch.h).
 *
 *   Heel    the shift with the pedal back, in semitones (0: the guitar as it is)
 *   Toe     the shift with the pedal down
 *   Pedal   where the pedal is, 0 % heel to 100 % toe: assign an expression pedal to it. In between, the pitch is in
 *           between, evenly in semitones. Left at 100 % the effect is a fixed interval: Toe
 *   Glide   how long the bend takes from heel to toe when Pedal jumps (a switch or a scene), and when the block is
 *           switched on: it starts at the heel. So with no expression pedal, a footswitch makes the bend
 *   Mix     the shifted sound against the dry one, at equal power: 100 % shifted alone, 50 % both (harmony). Where the
 *           shift is 0, only the dry sound plays: the two together would hollow each other out */
#pragma once
#include "os/osfx.h"

struct PitchPedal : os::Effect<PitchPedal> {
    static constexpr os::Info info = os::Info{"Pitch Pedal", os::Kind::Drive}.id("lib.pitch-pedal").author("Open Stomp");
    static constexpr const char *SEMIS[49] = {"-24", "-23", "-22", "-21", "-20", "-19", "-18", "-17", "-16", "-15", "-14", "-13", "-12",
                                              "-11", "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1", "0", "+1",
                                              "+2", "+3", "+4", "+5", "+6", "+7", "+8", "+9", "+10", "+11", "+12", "+13", "+14",
                                              "+15", "+16", "+17", "+18", "+19", "+20", "+21", "+22", "+23", "+24"};
    os::Knob heel{"Heel", SEMIS, 49, 24};
    os::Knob toe{"Toe", SEMIS, 49, 36};
    os::Knob pedal{"Pedal", 0.0f, 1.0f, 1.0f, os::Unit::Percent, os::Taper::Linear, os::Glide::None};
    os::Knob glide_ms{"Glide", 10.0f, 2000.0f, 40.0f, os::Unit::ms, os::Taper::Log};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    os::PolyShift ps;
    os::Smooth dry, wet;
    float pos = 0.0f;                                          /* where the bend is: 0 heel, 1 toe */

    void init(os::Host &h) { ps.init(h, fs()); }
    void reset() { ps.reset(); dry.reset(); wet.reset(); pos = 0.0f; }
    void block()
    {
        float most = (float)n() * 1000.0f / (glide_ms * fs()), to = pedal - pos;
        pos += to > most ? most : to < -most ? -most : to;
        float h = (float)(heel.index() - 24), st = h + ((float)(toe.index() - 24) - h) * pos;
        ps.set(st == 0.0f ? 1.0f : os::exp2(st * (1.0f / 12.0f)));
        float m = mix > 0.995f ? 1.0f : (float)mix, a = os::abs(st) * 4.0f;   /* (under a quarter of a semitone: toward dry) */
        if (m < 1.0f && a < 1.0f) m *= a;
        dry.to(m >= 1.0f ? 0.0f : os::cos(0.5f * os::pi * m));
        wet.to(m >= 1.0f ? 1.0f : os::sin(0.5f * os::pi * m));
        dry.glide(glide_k()); wet.glide(glide_k());
    }
    void run(const float *x, float *y, int n)
    {
        float s[os::MAX_BLOCK];
        ps.run(x, s, n);
        for (int i = 0; i < n; i++) { float f = frac(i); y[i] = x[i] * dry.at(f) + s[i] * wet.at(f); }
    }
};
OS_EFFECT(PitchPedal)
