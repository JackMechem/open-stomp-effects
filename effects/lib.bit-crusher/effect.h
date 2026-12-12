/* Bit Crusher: the sound of early digital gear. Each sample is rounded to fewer bits, and the signal is held between
 * samples taken at a lower rate, so tones fold back into odd, metallic harmonics. Tone softens the top; Mix blends
 * the clean signal back in. */
#pragma once
#include "os/osfx.h"

struct BitCrusher : os::Effect<BitCrusher> {
    static constexpr os::Info info = os::Info{"Bit Crusher", os::Kind::Drive}.id("lib.bit-crusher").author("Open Stomp");
    os::Knob bits{"Bits", 2.0f, 16.0f, 6.0f};
    os::Knob rate{"Rate", 1000.0f, 48000.0f, 12000.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.7f};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    os::LowPass1 lp1, lp2;
    float levels = 32.0f, inv_levels = 1.0f / 32.0f, inc = 0.25f, ph = 1.0f, held = 0.0f;

    void knobs_changed()
    {
        levels = os::exp2(bits - 1.0f);                        /* steps per unit: 6 bits, 32 each side of zero */
        inv_levels = 1.0f / levels;
        inc = rate / fs();
        float hz = os::exp_map(tone, 1500.0f, 20000.0f);
        lp1.set(hz, fs());
        lp2.set(hz, fs());
    }
    float crush(float x) const
    {
        float v = x * levels + 0.5f;                           /* round to the nearest step (floor, without libm) */
        int i = (int)v;
        if ((float)i > v) i--;
        return (float)i * inv_levels;
    }
    float sample(float x)
    {
        float m = ramp(mix);
        ph += inc;
        if (ph >= 1.0f) {                                      /* a new sample at the lower rate */
            ph -= 1.0f;
            held = crush(x);
        }
        float wet = lp2.tick(lp1.tick(held));
        return x + (wet - x) * m;
    }
};
OS_EFFECT(BitCrusher)
