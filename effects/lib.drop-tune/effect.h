/* Drop Tune: the whole guitar moved down (or up) by semitones, chords and all, as if it had been retuned. The
 * shifting is the SDK's PolyShift (os/pitch.h): one read head that jumps where the sound lines up with itself, and
 * jumps straight to the newest sound at every pick, so notes come out about a millisecond after they are played.
 *
 *   Tune   the shift, in semitones: -12 to -1 and +1 to +12
 *   Mix    the shifted sound against the dry one, at equal power: 100 % is the retuned guitar alone */
#pragma once
#include "os/osfx.h"

struct DropTune : os::Effect<DropTune> {
    static constexpr os::Info info = os::Info{"Drop Tune", os::Kind::Drive}.id("lib.drop-tune").author("Open Stomp");
    static constexpr const char *TUNE[24] = {"-12", "-11", "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1",
                                             "+1", "+2", "+3", "+4", "+5", "+6", "+7", "+8", "+9", "+10", "+11", "+12"};
    os::Knob tune{"Tune", TUNE, 24, 10};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    os::PolyShift ps;
    os::Smooth dry, wet;

    void init(os::Host &h) { ps.init(h, fs()); }
    void reset() { ps.reset(); dry.reset(); wet.reset(); }
    void knobs_changed()
    {
        dry.to(mix > 0.995f ? 0.0f : os::cos(0.5f * os::pi * mix));
        wet.to(mix > 0.995f ? 1.0f : os::sin(0.5f * os::pi * mix));
    }
    void block()
    {
        dry.glide(glide_k()); wet.glide(glide_k());
        int k = tune.index();
        ps.set(os::exp2((float)(k < 12 ? k - 12 : k - 11) * (1.0f / 12.0f)));
    }
    void run(const float *x, float *y, int n)
    {
        float s[os::MAX_BLOCK];
        ps.run(x, s, n);
        for (int i = 0; i < n; i++) { float f = frac(i); y[i] = x[i] * dry.at(f) + s[i] * wet.at(f); }
    }
};
OS_EFFECT(DropTune)
