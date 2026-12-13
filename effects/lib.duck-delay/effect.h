/* Duck Delay: a clean digital delay whose repeats duck while you play and come up when you stop, after the famous
 * late-eighties rack delay. The repeats stay out of the way of the notes and fill the gaps between phrases.
 *
 * The delay: one line, its repeats fed back through a gentle high cut (8 kHz) and low cut (60 Hz), so long trails
 * stay clean. The ducker: a peak follower on what comes in (attack 1 ms, release 40 ms). Above Threshold the repeats
 * are turned down, by up to Duck (0 to 30 dB: all of it 6 dB above Threshold); they come down in 5 ms and come back
 * up over Release once you play softer again. Only what you hear is ducked: the repeats keep circulating, so they
 * are there when you stop.
 *
 * Ping-Pong On: two lines, the first repeat on the left, the next on the right, and so on (each bounce one Feedback
 * step down). Sync: Own, or the tempo (tap / MIDI clock) times a note value.
 *
 * Stereo: Ping-Pong Off, the repeats go to both sides alike. A mono block plays every repeat (both lines'). The
 * repeats are fed the mix of the two sides; the ducker listens to it too. */
#pragma once
#include "os/osfx.h"

struct DuckDelay : os::Effect<DuckDelay> {
    static constexpr os::Info info = os::Info{"Duck Delay", os::Kind::Delay}.id("lib.duck-delay").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *ONOFF[2] = {"Off", "On"};
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 20.0f, 2000.0f, 400.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob feedback{"Feedback", 0.0f, 0.95f, 0.4f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob duck{"Duck", 0.0f, 30.0f, 18.0f, os::Unit::dB};
    os::Knob threshold{"Threshold", -60.0f, -10.0f, -35.0f, os::Unit::dB};
    os::Knob release{"Release", 50.0f, 2000.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob pingpong{"Ping-Pong", ONOFF, 2, 0};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    os::DelayLine a, b;                                         /* b: the right line, for Ping-Pong */
    os::LowPass1 hicut_a, hicut_b, locut_a, locut_b;
    os::Envelope level;
    float d = -1.0f, target = 0.0f, glide = 0.0f;
    float thr = 0.0f, inv_thr = 0.0f, depth = 0.0f;            /* the threshold (linear), 1 - the ducked gain */
    float g = 1.0f, k_down = 0.0f, k_up = 0.0f;                /* the repeats' gain now, its speeds down and up */
    float ea = 0.0f, eb = 0.0f;                                 /* the two lines' outputs */

    void init(os::Host &host)
    {
        int len = (int)(2.0f * fs()) + 8;                       /* 2 s */
        a.init(host, len);
        b.init(host, len);
        hicut_a.set(8000.0f, fs()); hicut_b.set(8000.0f, fs());
        locut_a.set(60.0f, fs()); locut_b.set(60.0f, fs());
        level.set(1.0f, 40.0f, fs());
        glide = 1.0f / (0.25f * fs());
        k_down = 1.0f - os::exp2(-1.44269504f / (0.005f * fs()));
    }
    void knobs_changed()
    {
        thr = os::db_to_gain(threshold);
        inv_thr = 1.0f / thr;
        depth = 1.0f - os::db_to_gain(-duck);
        k_up = 1.0f - os::exp2(-1.44269504f / (release * 0.001f * fs()));
    }
    float synced(float own) const
    {
        static constexpr os::Note NOTE[5] = {os::Note::Quarter, os::Note::DottedEighth, os::Note::Eighth,
                                             os::Note::EighthTriplet, os::Note::Sixteenth};
        int s = sync.index();
        return s <= 0 ? own : os::note_ms(bpm(), NOTE[s > 5 ? 4 : s - 1]);
    }
    void block()
    {
        float ms = synced(time);
        target = (ms < 2000.0f ? ms : 2000.0f) * 0.001f * fs();
        if (d < 0.0f) d = target;
    }
    /* one sample in; the lines' outputs in ea / eb; returns the ducking gain */
    float tick(float in, float fb)
    {
        float e = level.tick(in);
        float over = (e - thr) * inv_thr;                       /* 0 at Threshold, 1 at 6 dB above it */
        over = over < 0.0f ? 0.0f : over > 1.0f ? 1.0f : over;
        float t = 1.0f - depth * over;
        g += (t - g) * (t < g ? k_down : k_up);
        d += (target - d) * glide;
        ea = a.tapf(d);
        float fa = fb * locut_a.hp(hicut_a.tick(ea));
        if (pingpong.index()) {                                  /* a -> b -> a: each bounce one step down */
            eb = b.tapf(d);
            float fbb = fb * locut_b.hp(hicut_b.tick(eb));
            a.in(in + fbb);
            b.in(fa);
        } else {
            eb = 0.0f;
            a.in(in + fa);
        }
        return g;
    }
    float sample(float in)                                      /* a mono block: every repeat */
    {
        float fb = ramp(feedback), m = ramp(mix);
        float gain = tick(in, fb);
        return (ea + eb) * gain * m;
    }
    void sample(float &l, float &r)
    {
        float fb = ramp(feedback), m = ramp(mix);
        float gain = tick(0.5f * (l + r), fb) * m;
        bool pp = pingpong.index();
        l = ea * gain;
        r = (pp ? eb : ea) * gain;
    }
};
OS_EFFECT(DuckDelay)
