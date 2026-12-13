/* Cocked Wah: a wah pedal parked at one spot, the nasal, honky midrange of a half-open Cry Baby used as a fixed
 * filter. The inductor wah's circuit is a transistor stage with a 500 mH inductor and two capacitors in its feedback:
 * a resonant band-pass whose centre the treadle's pot moves, with a little of the low end leaking past it (more at
 * the heel, where the peak sits low). Here:
 *
 *   resonance   a state-variable filter (TPT): its band-pass, scaled to 0 dB at the peak, plus a quarter of its
 *               low-pass, scaled the same way (the lows: about 25 dB under the peak at the default Q)
 *   Position    the treadle: 350 Hz (heel) to 2.2 kHz (toe), in even steps of pitch, as the pot's taper gives it
 *   Q           how sharp the peak is: 1.5 (a soft, wide vowel) to 10 (a whistling, narrow one); a stock Cry Baby
 *               is around 4 to 5
 *   the stage   the transistor's mild rounding of loud peaks: a soft curve, inaudible at normal levels
 *   Level       the output: at noon about as loud as bypass at any Position and Q (a band-pass throws away most
 *               of a guitar's energy, so the loss is made up from a table measured on the test recording),
 *               -15 to +15 dB around it */
#pragma once
#include "os/osfx.h"

struct CockedWah : os::Effect<CockedWah> {
    static constexpr os::Info info = os::Info{"Cocked Wah", os::Kind::Drive}.id("lib.cocked-wah").author("Open Stomp");
    os::Knob position{"Position", 0.0f, 1.0f, 0.45f, os::Unit::Percent};
    os::Knob q{"Q", 1.5f, 10.0f, 4.5f, os::Unit::None, os::Taper::Log};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};

    /* dB to add at Position 0, 1/8, ... 1 at Q 4.5 (measured on tools/test_signal.py's recording); other Qs scale
     * with the bandwidth: + 10 log10(Q / 4.5) */
    static constexpr float LOUDNESS[9] = {11.0f, 10.0f, 9.2f, 8.9f, 8.8f, 9.0f, 8.8f, 8.7f, 9.2f};

    float g = 0, k = 0.25f, a1 = 1, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;   /* the filter (TPT state-variable) */
    os::Smooth comp, out;

    void knobs_changed()
    {
        float fc = os::exp_map(position, 350.0f, 2200.0f);
        k = 1.0f / q;
        g = os::tan(os::pi * fc / fs());
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        comp.to(os::db_to_gain(os::table(LOUDNESS, position) + 10.0f * os::log2(q * (1.0f / 4.5f)) * 0.30103f));
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f)));
    }
    void block() { comp.glide(glide_k()); out.glide(glide_k()); }
    void reset() { ic1 = ic2 = 0.0f; comp.reset(); out.reset(); }
    void run(const float *x, float *y, int n)
    {
        const float kk = k, b1 = a1, b2 = a2, b3 = a3;
        float s1 = ic1, s2 = ic2;
        for (int i = 0; i < n; i++) {
            float v3 = x[i] - s2, v1 = b1 * s1 + b2 * v3, v2 = s2 + b2 * s1 + b3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            float wah = kk * (v1 + 0.25f * v2);                /* band-pass at 0 dB, a quarter of the low end */
            float f = frac(i);
            y[i] = 2.0f * os::sat(0.5f * wah * comp.at(f)) * out.at(f);   /* the stage, then the volume */
        }
        ic1 = s1; ic2 = s2;
    }
};
OS_EFFECT(CockedWah)
