/* GEB7: a seven-band graphic equalizer for bass (a Boss GEB-7), sliders at 50, 120, 400, 500, 800 Hz, 4.5 kHz and
 * 10 kHz, each +-15 dB, and a Level.
 *
 *   bands     seven peaking (bell) filters in a row, each a state-variable filter (trapezoidal, Zavalishin's form,
 *             which stays clean while a slider moves) with its band output added back. As in an analog graphic
 *             EQ's gyrator bands, a band is wide when moved a little and narrows as it goes toward +-15 dB
 *             (proportional Q): small moves shade the tone broadly, big ones dig or lift a narrow spot. The bands'
 *             widths at full travel follow the original's spacing: wide at 50 and 120 Hz, narrower in the mids,
 *             where 400 and 500 Hz sit close together, wide again for 4.5 and 10 kHz
 *   Level     the output, -15 to +15 dB; at 0 dB with every slider at 0 the block is exactly as loud as off
 *
 * Each section's coefficients are worked out when its slider moves (glided, so a slider doesn't click); at 0 dB a
 * section passes the signal unchanged. The band's share added back is ramped across the block, so a moving slider
 * doesn't step. */
#pragma once
#include "os/osfx.h"

struct Geb7 : os::Effect<Geb7> {
    static constexpr os::Info info = os::Info{"GEB7", os::Kind::Drive}.id("lib.geb7").author("Open Stomp");
    os::Knob b50{"50 Hz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b120{"120 Hz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b400{"400 Hz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b500{"500 Hz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b800{"800 Hz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b4k5{"4.5 kHz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob b10k{"10 kHz", -15.0f, 15.0f, 0.0f, os::Unit::dB};
    os::Knob level{"Level", -15.0f, 15.0f, 0.0f, os::Unit::dB};

    static constexpr int N = 7;
    static constexpr float FREQ[N] = {50.0f, 120.0f, 400.0f, 500.0f, 800.0f, 4500.0f, 10000.0f};
    static constexpr float Q_FULL[N] = {1.4f, 1.4f, 2.4f, 2.4f, 2.0f, 1.2f, 1.0f};   /* the Q at +-15 dB */

    struct Bell {                                              /* a TPT state-variable bell: x + m1 * band */
        float a1 = 1, a2 = 0, a3 = 0, m1 = 0, s1 = 0, s2 = 0;
        float m0 = 0, dm = 0;                                  /* (m1 ramped across a block: from m0 by dm a sample) */
        void set(float fc, float q, float db, float fs)
        {
            float A = os::pow10(db * 0.025f), g = os::tan(os::pi * fc / fs), k = 1.0f / (q * A);
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; m1 = k * (A * A - 1.0f);
        }
        void begin(float inv_n) { dm = (m1 - m0) * inv_n; }  /* at a block's start; m0: the last block's m1 */
        float tick(float x)
        {
            float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            m0 += dm;
            return x + m0 * v1;
        }
    };
    Bell band[N];
    os::Smooth out;
    bool first = true;

    void knobs_changed()
    {
        const os::Knob *k[N] = {&b50, &b120, &b400, &b500, &b800, &b4k5, &b10k};
        for (int i = 0; i < N; i++) {
            float g = *k[i], a = os::abs(g) * (1.0f / 15.0f);
            band[i].set(FREQ[i], Q_FULL[i] * (0.45f + 0.55f * a), g, fs());   /* (proportional Q) */
        }
        out.to(os::db_to_gain(level));
    }
    void reset() { for (Bell &b : band) b.s1 = b.s2 = 0.0f; out.reset(); first = true; }
    void block()
    {
        out.glide(glide_k());
        float inv = 1.0f / (float)n();
        for (Bell &b : band) { if (first) b.m0 = b.m1; b.begin(inv); }
        first = false;
    }
    void run(const float *x, float *y, int n)
    {
        Bell b0 = band[0], b1 = band[1], b2 = band[2], b3 = band[3], b4 = band[4], b5 = band[5], b6 = band[6];
        for (int i = 0; i < n; i++) {
            float v = b0.tick(x[i]);
            v = b1.tick(v); v = b2.tick(v); v = b3.tick(v); v = b4.tick(v); v = b5.tick(v); v = b6.tick(v);
            y[i] = v * out.at(frac(i));
        }
        band[0] = b0; band[1] = b1; band[2] = b2; band[3] = b3; band[4] = b4; band[5] = b5; band[6] = b6;
    }
};
OS_EFFECT(Geb7)
