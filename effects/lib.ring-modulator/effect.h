/* Ring Modulator: the guitar multiplied by a sine wave. Each note becomes two, at the sum and the difference of its
 * pitch and the Frequency, so chords turn into bells, robots and clangs. Sweep moves the frequency up and down by up
 * to an octave and a half each way, at Sweep Rate. Stereo: the right side is multiplied by the same wave a quarter
 * turn on (a cosine), which spreads the sound; a mono block plays the left side alone. */
#pragma once
#include "os/osfx.h"

struct RingModulator : os::Effect<RingModulator> {
    static constexpr os::Info info = os::Info{"Ring Modulator", os::Kind::Mod}.id("lib.ring-modulator").author("Open Stomp")
                                         .stereo();
    os::Knob freq{"Frequency", 20.0f, 2000.0f, 300.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob sweep{"Sweep", 0.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob speed{"Sweep Rate", 0.1f, 10.0f, 1.0f, os::Unit::Hz, os::Taper::Log};

    os::Lfo lfo;
    os::DcBlock dc, dc_r;                                      /* (DC in would leak the carrier through) */
    float c = 1.0f, s = 0.0f, cw = 1.0f, sw = 0.0f;            /* the carrier, cos + j sin, and its turn per sample */

    void block()
    {
        lfo.block(speed, n(), fs());
        float hz = freq * os::exp2(1.5f * sweep * lfo.a);
        if (hz > 0.45f * fs()) hz = 0.45f * fs();
        float w = os::two_pi * hz / fs();
        cw = os::cos(w);
        sw = os::sin(w);
        float g = 1.5f - 0.5f * (c * c + s * s);               /* keep the carrier's level at 1 */
        c *= g;
        s *= g;
    }
    void turn()
    {
        float nc = c * cw - s * sw;
        s = s * cw + c * sw;
        c = nc;
    }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float m = ramp(mix);
        turn();
        return x + (dc.tick(x) * s - x) * m;
    }
    void sample(float &l, float &r)
    {
        float m = ramp(mix);
        turn();
        l = l + (dc.tick(l) * s - l) * m;
        r = r + (dc_r.tick(r) * c - r) * m;
    }
};
OS_EFFECT(RingModulator)
