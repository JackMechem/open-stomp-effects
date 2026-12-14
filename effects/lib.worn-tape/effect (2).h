/* Worn Tape: the guitar played back from a tired cassette or a warped record, after the Chase Bliss Warped Vinyl and
 * Generation Loss: the pitch drifts and wavers, the top and bottom are gone, and hiss and crackle sit underneath.
 *
 * The transport: the guitar goes through a short line (5 ms) read at a moving place. Wow moves it slowly: a 0.7 Hz
 * sine with a random drift on top (a new random target every 0.4 .. 1.2 s, reached along a cosine), up to 3.5 ms
 * each way (about 30 cents of pitch at the top). Flutter moves it quickly: 9.3 and 13.7 Hz sines, up to 0.25 ms
 * (about 24 cents). The machine (Age): what comes back is band-limited by a two-pole high-pass (25 .. 220 Hz) and
 * low-pass (16 .. 2.5 kHz), and gently saturated, harder as it ages. The medium (Noise): hiss (white noise through
 * the same low-pass) and crackle, short decaying ticks at random, a few a second, and now and then a softer pop.
 *
 *   Wow     the slow pitch drift's depth (its rate rises a little with it)
 *   Flutter the fast waver's depth
 *   Age     from a good machine to a worn one: the bandwidth narrows, the saturation grows
 *   Noise   hiss and crackle, from none to plenty
 *   Mix     the worn sound against the clean one: 100 % is all tape, lower settings chorus with the dry guitar
 *
 * Stereo: both sides on the same transport (the same wow), the right side's flutter half a turn on and its noise
 * its own; a stereo input's two sides each through their own line (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

struct WornTape : os::Effect<WornTape> {
    static constexpr os::Info info = os::Info{"Worn Tape", os::Kind::Mod}.id("lib.worn-tape").author("Open Stomp")
                                         .warm(15).stereo();
    os::Knob wow{"Wow", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob flutter{"Flutter", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob age{"Age", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob noise{"Noise", 0.0f, 1.0f, 0.25f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    struct Side {                                                       /* one channel of the machine */
        os::Ring line;
        os::Biquad hp, lp;
        os::LowPass1 hiss_lp;
        os::Biquad tick_bp;
        os::Noise rnd;
        float tick = 0.0f, pop = 0.0f, pop_lp = 0.0f;                   /* the crackle's decaying states */
    };
    Side s[2];
    os::Noise drift_rnd;
    float wow_ph = 0.0f, fl_ph = 0.0f, fl_ph2 = 0.0f;
    float drift_a = 0.0f, drift_b = 0.0f, drift_t = 0.0f, drift_len = 1.0f;   /* the random drift: from a to b */
    float d0[2] = {}, d1[2] = {};                                       /* each side's delay at the block's ends */
    float drive = 1.0f, makeup = 1.0f, hiss = 0.0f, crackle = 0.0f, tick_k = 0.0f, pop_k = 0.0f;

    void init(os::Host &h)
    {
        for (int i = 0; i < 2; i++) { s[i].line.init(h, 1024); s[i].rnd.s = 12345u + 777u * (uint32_t)i; }
        drift_rnd.s = 4242u;
        tick_k = os::exp2(-1.44269504f / (0.0003f * fs()));            /* a tick dies in 0.3 ms, a pop in 4 ms */
        pop_k = os::exp2(-1.44269504f / (0.004f * fs()));
        for (int i = 0; i < 2; i++) s[i].tick_bp.bandpass(3000.0f, 0.8f, fs());
        float d = delay(0);
        d0[0] = d1[0] = d0[1] = d1[1] = d;
    }
    void knobs_changed()
    {
        for (int i = 0; i < 2; i++) {
            s[i].hp.highpass(25.0f * os::exp2(3.14f * age), 0.6f, fs());    /* 25 .. 220 Hz */
            s[i].lp.lowpass(16000.0f * os::exp2(-2.68f * age), 0.6f, fs()); /* 16 .. 2.5 kHz */
            s[i].hiss_lp.set(16000.0f * os::exp2(-2.68f * age), fs());
        }
        drive = 1.0f + 2.5f * age * age;
        makeup = (1.0f + 0.15f * age) / drive;                         /* (small signals: unity, less what age cuts) */
        hiss = 0.0004f * os::exp2(6.0f * noise) * (noise > 0.001f ? 1.0f : 0.0f);   /* -68 .. -32 dBFS */
        crackle = noise * noise;
    }
    /* side i's delay (samples) now, from the phases: 5 ms + wow + flutter */
    float delay(int i) const
    {
        float c = (drift_t / drift_len), u = 0.5f - 0.5f * os::cos(os::pi * c);
        float drift = drift_a + (drift_b - drift_a) * u;
        float w = (0.6f * os::sin(os::two_pi * wow_ph) + 0.4f * drift) * 3.5f * wow;
        float fp = fl_ph + 0.5f * (float)i, fp2 = fl_ph2 + 0.5f * (float)i;
        float f = (0.75f * os::sin(os::two_pi * fp) + 0.25f * os::sin(os::two_pi * fp2)) * 0.25f * flutter;
        return (5.0f + w + f) * 0.001f * fs();
    }
    void block()
    {
        float dt = (float)n() / fs();
        wow_ph += (0.55f + 0.3f * wow) * dt;
        if (wow_ph >= 1.0f) wow_ph -= 1.0f;
        fl_ph += 9.3f * dt;
        if (fl_ph >= 1.0f) fl_ph -= 1.0f;
        fl_ph2 += 13.7f * dt;
        if (fl_ph2 >= 1.0f) fl_ph2 -= 1.0f;
        drift_t += dt;
        if (drift_t >= drift_len) {                                     /* the next random target */
            drift_t -= drift_len;
            drift_a = drift_b;
            drift_b = drift_rnd.next();
            drift_len = 0.8f + 0.4f * drift_rnd.next();                 /* 0.4 .. 1.2 s */
        }
        for (int i = 0; i < 2; i++) { d0[i] = d1[i]; d1[i] = delay(i); }
    }
    float machine(Side &c, float x, float d, float m)                   /* one side, one sample */
    {
        c.line.push(x);
        float y = c.line.read(d);
        y = os::sat(c.hp.tick(c.lp.tick(y)) * drive) * makeup;
        /* the medium: hiss, ticks and pops */
        float h = c.hiss_lp.tick(c.rnd.next()) * hiss;
        float r = c.rnd.next();
        if (r > 1.0f - 0.0004f * crackle) c.tick += 0.08f * crackle * (r > 0.99999f ? 1.0f : 0.5f) * c.rnd.next();
        if (r < -1.0f + 0.00002f * crackle) c.pop += 0.15f * crackle;
        c.tick *= tick_k;
        c.pop *= pop_k;
        c.pop_lp += 0.05f * (c.pop - c.pop_lp);
        float n = h + c.tick_bp.tick(c.tick) + c.pop_lp;
        return x + (y + n - x) * m;
    }
    float sample(float x)
    {
        float f = frac();
        return machine(s[0], x, d0[0] + (d1[0] - d0[0]) * f, ramp(mix));
    }
    void sample(float &l, float &r)
    {
        float f = frac(), m = ramp(mix);
        l = machine(s[0], l, d0[0] + (d1[0] - d0[0]) * f, m);
        r = machine(s[1], r, d0[1] + (d1[1] - d0[1]) * f, m);
    }
};
OS_EFFECT(WornTape)
