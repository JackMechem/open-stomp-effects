/* Ping Pong: two delays in one, after the dual mode of a well-known boutique multi-delay. Delay 1 runs at Time, delay
 * 2 at Ratio times it (1/4 .. 2: say Time on a quarter note and Ratio 3/4 for a dotted eighth against it). Mode wires
 * them up:
 *   Series     delay 1 feeds delay 2: every repeat of delay 1 comes back again from delay 2 (repeats at T1, T1 + T2,
 *              ...), each delay feeding back on itself.
 *   Parallel   both are fed the guitar, each feeding back on itself: two rhythms at once.
 *   Ping-Pong  the repeats bounce between them: delay 1 on the left at T1, delay 2 on the right T2 later, then delay
 *              1 again; each bounce takes the square root of Repeats, so a round trip (left and back) is one
 *              Repeats step down and the two sides stay near the same level.
 * Both lines feed back through a low cut (60 Hz) and Filter, a high cut from 1 kHz (dark, the repeats fade into a
 * murmur) to 16 kHz (clean). A new Mode fades over its wiring in a few blocks; a new Time or Ratio glides. Sync: Own,
 * or the tempo (tap / MIDI clock) times a note value, which sets delay 1.
 *
 * Stereo: delay 1 on the left and delay 2 on the right (Series and Parallel: each with a little of the other in it).
 * A mono block plays both delays. The repeats are fed the mix of the two sides. */
#pragma once
#include "os/osfx.h"

struct PingPong : os::Effect<PingPong> {
    static constexpr os::Info info = os::Info{"Ping Pong", os::Kind::Delay}.id("lib.ping-pong").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *RATIOS[9] = {"1/4", "1/3", "1/2", "2/3", "3/4", "1", "4/3", "3/2", "2"};
    static constexpr float RATIO[9] = {0.25f, 0.333333333f, 0.5f, 0.666666667f, 0.75f, 1.0f, 1.333333333f, 1.5f, 2.0f};
    static constexpr const char *MODES[3] = {"Series", "Parallel", "Ping-Pong"};
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 20.0f, 2000.0f, 500.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob ratio{"Ratio", RATIOS, 9, 4};
    os::Knob repeats{"Repeats", 0.0f, 0.95f, 0.45f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.45f, os::Unit::Percent};
    os::Knob mode{"Mode", MODES, 3, 2};
    os::Knob filter{"Filter", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    os::DelayLine one, two;
    os::LowPass1 hi1, hi2, lo1, lo2;
    float d1 = -1.0f, d2 = -1.0f, t1 = 0.0f, t2 = 0.0f, glide = 0.0f;
    /* the wiring, glided: u = Series + Parallel (1 - u: Ping-Pong), p = Parallel; last block's and this block's */
    float u_t = 0.0f, p_t = 0.0f, u0 = 0.0f, u1 = 0.0f, p0 = 0.0f, p1 = 0.0f;
    bool first = true;
    float e1 = 0.0f, e2 = 0.0f;                                 /* the two delays' outputs now */

    void init(os::Host &host)
    {
        int len = (int)(2.0f * fs()) + 8;                       /* 2 s each */
        one.init(host, len);
        two.init(host, len);
        lo1.set(60.0f, fs()); lo2.set(60.0f, fs());
        glide = 1.0f / (0.25f * fs());
    }
    void knobs_changed()
    {
        float fc = os::exp_map(filter, 1000.0f, 16000.0f);
        hi1.set(fc, fs()); hi2.set(fc, fs());
        int m = mode.index();
        u_t = m == 2 ? 0.0f : 1.0f;
        p_t = m == 1 ? 1.0f : 0.0f;
    }
    float synced(float own) const
    {
        static constexpr os::Note NOTE[5] = {os::Note::Quarter, os::Note::DottedEighth, os::Note::Eighth,
                                             os::Note::EighthTriplet, os::Note::Sixteenth};
        int s = sync.index();
        return s <= 0 ? own : os::note_ms(bpm(), NOTE[s > 5 ? 4 : s - 1]);
    }
    static float clamp_ms(float ms) { return ms < 20.0f ? 20.0f : ms > 2000.0f ? 2000.0f : ms; }
    void block()
    {
        float ms = clamp_ms(synced(time));
        int r = ratio.index();
        t1 = ms * 0.001f * fs();
        t2 = clamp_ms(ms * RATIO[r < 0 ? 0 : r > 8 ? 8 : r]) * 0.001f * fs();
        if (d1 < 0.0f) { d1 = t1; d2 = t2; }
        u0 = first ? u_t : u1; u1 = first ? u_t : u1 + (u_t - u1) * glide_k();
        p0 = first ? p_t : p1; p1 = first ? p_t : p1 + (p_t - p1) * glide_k();
        first = false;
    }
    /* one sample in; e1 / e2 out; returns u (for the output's mix) */
    float tick(float in, float fb)
    {
        float f = frac(), u = u0 + (u1 - u0) * f, p = p0 + (p1 - p0) * f;
        d1 += (t1 - d1) * glide;
        d2 += (t2 - d2) * glide;
        e1 = one.tapf(d1);
        e2 = two.tapf(d2);
        float c_self = fb * u, c_cross = os::sqrt(fb) * (1.0f - u);   /* each on itself / Ping-Pong's bounce */
        float x1 = in + c_self * e1 + c_cross * e2;
        float x2 = p * in + (u - p) * e1 + c_self * e2 + c_cross * e1;   /* (u - p: Series) */
        one.in(lo1.hp(hi1.tick(x1)));
        two.in(lo2.hp(hi2.tick(x2)));
        return u;
    }
    float sample(float in)                                      /* a mono block: both delays */
    {
        float fb = ramp(repeats), m = ramp(mix);
        float u = tick(in, fb);
        return (e1 + e2) * m * (1.0f - 0.3f * u);
    }
    void sample(float &l, float &r)
    {
        float fb = ramp(repeats), m = ramp(mix);
        float u = tick(0.5f * (l + r), fb);
        float own = m * (1.0f - 0.2f * u), other = m * 0.3f * u;   /* Series / Parallel: a little of the other */
        l = own * e1 + other * e2;
        r = own * e2 + other * e1;
    }
};
OS_EFFECT(PingPong)
