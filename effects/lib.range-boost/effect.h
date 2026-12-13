/* Range Boost: the one-transistor germanium treble booster of the 1960s (a Rangemaster): it cuts the lows, lifts the
 * upper mids and treble by about 20 dB and adds a gritty, lopsided edge on hard picks, made to push an amp that is
 * already near breaking up. Volts throughout (1.0 = 1 V). Its stages, as on the schematic:
 *
 *   Range     the input cap into the transistor's low input impedance: what is boosted. Treble: the original
 *             5 nF, a high-pass at 1.8 kHz (about -25 dB at 100 Hz against the treble); Mid: a larger cap, from
 *             400 Hz; Full: from 60 Hz, the whole guitar
 *   the       a germanium transistor with its emitter bypassed: about x12. Its output swings about 2 V before it
 *   OC44      clips, unevenly: a sharp edge where it saturates, a soft one where it cuts off. So soft playing stays
 *             clean and hard picks get a gritty edge; its slow germanium rounds the top from 10 kHz
 *   Volume    the output pot. At noon about as loud as the block switched off, for each Range (measured on the test
 *             recording), -15 to +15 dB around that: turn it up to push the amp
 *
 * The transistor runs at 2x, with an IIR half-band filter (below). */
#pragma once
#include "os/osfx.h"

struct RangeBoost : os::Effect<RangeBoost> {
    static constexpr os::Info info = os::Info{"Range Boost", os::Kind::Drive}.id("lib.range-boost").author("Open Stomp");
    static constexpr const char *RANGES[3] = {"Treble", "Mid", "Full"};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob range{"Range", RANGES, 3, 0};

    static constexpr float CORNER[3] = {1800.0f, 400.0f, 60.0f};
    /* dB to add per Range, so that Volume at noon matches the block switched off */
    static constexpr float LOUDNESS[3] = {-14.28f, -17.78f, -18.86f};

    /* ---- 2x oversampling: a pair of all-pass chains (a polyphase IIR half-band filter: the classic elliptic design,
     * as in Laurent de Soras' HIIR; coefficients worked out for it): 48 -> 96 kHz with 6 all-passes, flat to 20 kHz,
     * -75 dB from 28 kHz. Its phase isn't linear, which a boost doesn't mind, and it costs a fraction of a FIR. */
    template <int N> struct Allpasses {                        /* first-order all-passes in z^-2, alternating paths */
        float s[N + 2] = {};                                   /* s[i]: section i's last input (= i - 2's output) */
        float path(const float *c, float x, int p)
        {
            int i = p;
            for (; i < N; i += 2) { float y = c[i] * (x - s[i + 2]) + s[i]; s[i] = x; x = y; }
            s[i] = x;                                          /* (the path's last output) */
            return x;
        }
        void up(const float *c, float x, float &a, float &b) { a = path(c, x, 0); b = path(c, x, 1); }
        float down(const float *c, float early, float late) { return 0.5f * (path(c, late, 0) + path(c, early, 1)); }
    };
    static constexpr float C1[6] = {0.066691630f, 0.235677025f, 0.441964767f, 0.634402038f, 0.795088604f, 0.932599892f};
    Allpasses<6> up, down;

    static float oc44(float v) { return 2.0f * os::asym_clip(0.5f * v, 0.5f, 0.2f, 0.75f); }

    os::HighPass1 in_cap;
    os::LowPass1 ge;
    os::DcBlock dc;
    os::Smooth out;
    int at = -1;

    void init(os::Host &) { ge.set(10000.0f, fs()); }
    void knobs_changed()
    {
        int r = range.index();
        if (r != at) { in_cap.set(CORNER[r], fs()); at = r; }
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f) + LOUDNESS[r]));
    }
    void block() { out.glide(glide_k()); }
    float sample(float x)
    {
        float a, b;
        up.up(C1, 12.0f * in_cap.tick(x), a, b);
        float v = down.down(C1, oc44(a), oc44(b));
        return ge.tick(dc.tick(v)) * out.at(frac());
    }
};
OS_EFFECT(RangeBoost)
