// JHS Prestige-inspired buffer / clean boost for the Open Stomp effect SDK.
//
// This is a behavioral approximation, NOT a verified circuit-level model.
// The real pedal provides buffering/enhancement at low settings and up to
// approximately +27 dB of gain. Amp breakup should occur downstream.
//
// License: GPL-3.0, consistent with the reference effect repository.
#include "os/osfx.h"

namespace prestige {
constexpr float kPi = 3.14159265358979f;

inline float clamp01(float x) {
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

// Same high-frequency-safe tan approximation style as the reference TS9.
inline float tanApprox(float x) {
    const float x2 = x * x;
    return x * (945.0f - 105.0f * x2 + x2 * x2) /
           (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}

// Zero-delay-feedback (trapezoidal) one-pole low-pass.
struct OnePole {
    float g = 0.0f;
    float s = 0.0f;

    void setCutoff(float fc, float fs) {
        const float maxFc = 0.25f * fs;
        if (fc > maxFc) fc = maxFc;
        const float t = tanApprox(kPi * fc / fs);
        g = t / (1.0f + t);
    }
    inline float lowpass(float x) {
        const float v = (x - s) * g;
        const float y = v + s;
        s = y + v;
        return y;
    }
    void reset() { s = 0.0f; }
};

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// Piecewise gain law: 0, +3, +10, +18, +27 dB at 0/25/50/75/100%.
// Amplitude values are rounded equivalents of these dB values.
// This curve is a tuning choice, NOT measured hardware potentiometer data.
inline float gainFromKnob(float k) {
    k = clamp01(k);
    if (k < 0.25f) return lerp(1.0f, 1.41254f, k * 4.0f);
    if (k < 0.50f) return lerp(1.41254f, 3.16228f, (k - 0.25f) * 4.0f);
    if (k < 0.75f) return lerp(3.16228f, 7.94328f, (k - 0.50f) * 4.0f);
    return lerp(7.94328f, 22.38721f, (k - 0.75f) * 4.0f);
}
} // namespace prestige

struct Prestige : os::Effect<Prestige> {
    static constexpr os::Info info =
        os::Info{"Prestige", os::Kind::Drive}.id("buckstab.prestige").author("Open Stomp");

    // The hardware has a single VOLUME control.
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.25f, os::Unit::Percent};

    prestige::OnePole dcBlock, presenceLp;
    float targetGain = 1.0f;
    float smoothedGain = 1.0f;
    float smoothingCoef = 1.0f;
    float highGain = 1.08f;

    void init(os::Host &) {
        dcBlock.setCutoff(18.0f, fs());
        presenceLp.setCutoff(3000.0f, fs());
        // ~5 ms one-pole smoothing, avoiding clicks when changing Volume.
        smoothingCoef = 1.0f / (0.005f * fs());
        if (smoothingCoef > 1.0f) smoothingCoef = 1.0f;
    }

    void reset() {
        dcBlock.reset();
        presenceLp.reset();
        smoothedGain = targetGain;
    }

    void knobs_changed() {
        const float v = prestige::clamp01(volume);
        targetGain = prestige::gainFromKnob(v);
        // Gentle high-frequency 'enhancer' at low settings only, decaying
        // to unity at full boost. Deliberately subtle; not measured EQ.
        highGain = 1.0f + 0.08f * (1.0f - v);
    }

    float sample(float in) {
        // AC coupling / input buffer approximation.
        const float x = in - dcBlock.lowpass(in);

        // Tiny presence lift (>~3 kHz); lows and mids are kept intact.
        const float lo = presenceLp.lowpass(x);
        const float enhanced = lo + highGain * (x - lo);

        // Clean boost. Preserve the output amplitude: the following amp or
        // drive effect is what should break up when driven hard.
        smoothedGain += smoothingCoef * (targetGain - smoothedGain);
        return enhanced * smoothedGain;
    }
};

OS_EFFECT(Prestige)