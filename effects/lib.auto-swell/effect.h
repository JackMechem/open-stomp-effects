/* Auto Swell: every note fades in, as if played with the volume knob, for violin-like swells and pads. A new note is
 * one that is louder than Sensitivity and jumps well above what is still ringing (6 dB); its swell starts from
 * silence and reaches full level over Attack. The sound is heard 1.5 ms late, so that a new note is found before its
 * pick is heard: the previous note fades out in that time, without a click. Level sets the output. */
#pragma once
#include "os/osfx.h"

struct AutoSwell : os::Effect<AutoSwell> {
    static constexpr os::Info info = os::Info{"Auto Swell", os::Kind::Drive}.id("lib.auto-swell").author("Open Stomp");
    os::Knob sens{"Sensitivity", 0.0f, 1.0f, 0.5f};
    os::Knob attack{"Attack", 50.0f, 3000.0f, 500.0f, os::Unit::ms, os::Taper::Log};
    os::Knob level{"Level", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    static constexpr int AHEAD = 72;                           /* 1.5 ms at 48 kHz: the look-ahead */
    float line[AHEAD] = {};
    int at = 0;
    os::Envelope fast, slow;
    os::Smooth out;
    float thr = 0.01f, step = 0.0f, k_down = 0.0f, k_up = 0.0f;
    float swell = 1.0f, gain = 1.0f;                           /* 0..1 along the swell; the gain playing now */
    int hold = 0, hold_len = 0;                                /* samples until a new note can start a swell again */

    void init(os::Host &)
    {
        fast.set(0.3f, 30.0f, fs());                           /* follows the pick */
        slow.set(20.0f, 300.0f, fs());                         /* what is ringing */
        k_down = 1.0f - os::exp2(-1.44269504f / (0.0004f * fs()));   /* the old note out, inside the look-ahead */
        k_up = 1.0f - os::exp2(-1.44269504f / (0.003f * fs()));
        hold_len = (int)(0.08f * fs());
    }
    void knobs_changed()
    {
        thr = os::db_to_gain(os::lin(sens, -20.0f, -60.0f));
        step = 1000.0f / (attack * fs());
        out.to(os::db_to_gain(level));
    }
    void block() { out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        for (int i = 0; i < n; i++) {
            float in = x[i];
            float f = fast.tick(in), s = slow.tick(in);
            if (hold > 0) {
                hold--;
            } else if (f > thr && f > 2.0f * s) {              /* a new note */
                swell = -step * (float)AHEAD;                  /* 0 as its pick reaches the output */
                hold = hold_len;
            }
            swell += step;
            if (swell > 1.0f) swell = 1.0f;
            float t = swell > 0.0f ? swell * swell : 0.0f;
            gain += (t - gain) * (t < gain ? k_down : k_up);
            float late = line[at];                             /* what came in AHEAD samples ago */
            line[at] = in;
            if (++at == AHEAD) at = 0;
            y[i] = late * gain * out.at(frac(i));
        }
    }
};
OS_EFFECT(AutoSwell)
