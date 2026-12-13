/* Swell Echo: every note fades in, as if played with the guitar's volume knob, into a delay with a little
 * modulation: violin-like swells that trail off into soft, wavering repeats. After the auto-volume echo of a
 * well-known green delay modeler.
 *
 * The swell: a new note is one louder than Sensitivity (-20 to -60 dBFS) that jumps well above what is still
 * ringing (6 dB). Its swell starts from silence and reaches full level over Swell Time (a square-law curve, as a
 * volume pot turned at an even speed sounds). The sound is heard 1.5 ms late, so a new note is found before its pick
 * is heard: the note before fades out in that time, without a click. The dry signal swells too: the effect returns
 * the swelled signal minus what it was fed, so the host's dry part (Info::ring_out adds it) is replaced by the
 * swelled one while the effect is on. Switched off, the dry signal is back as it was, and the repeats ring out.
 *
 * The delay: the swelled sound into one line, its repeats fed back through a high cut (7 kHz), read by a head that
 * a 0.9 Hz sine moves by up to 3 ms (Mod), so the repeats waver in pitch like a tape echo. Sync: Own, or the tempo
 * (tap / MIDI clock) times a note value.
 *
 * Stereo: the right side's repeats are read with the opposite swing of the head, which spreads them; each side's
 * dry signal swells on its own side (both by the same swell, found in their mix). The repeats are fed the mix of the
 * two sides. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct SwellEcho : os::Effect<SwellEcho> {
    static constexpr os::Info info = os::Info{"Swell Echo", os::Kind::Delay}.id("lib.swell-echo").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 20.0f, 2000.0f, 450.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob repeats{"Repeats", 0.0f, 0.95f, 0.45f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob swell_time{"Swell Time", 50.0f, 3000.0f, 400.0f, os::Unit::ms, os::Taper::Log};
    os::Knob mod{"Mod", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob sens{"Sensitivity", 0.0f, 1.0f, 0.5f};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    static constexpr int AHEAD = 72;                           /* 1.5 ms at 48 kHz: the look-ahead */
    float late_l[AHEAD] = {}, late_r[AHEAD] = {};
    int at = 0;
    os::Envelope fast, slow;
    float thr = 0.01f, step = 0.0f, k_down = 0.0f, k_up = 0.0f;
    float swell = 1.0f, gain = 1.0f;                           /* 0..1 along the swell; the gain playing now */
    int hold = 0, hold_len = 0;                                /* samples until a new note can start a swell again */

    os::Ring line;
    os::LowPass1 hicut;
    os::Lfo lfo;
    os::Smooth depth;
    float d = -1.0f, target = 0.0f, glide = 0.0f;

    void init(os::Host &host)
    {
        line.init(host, 1u << 17);                              /* 2.73 s */
        hicut.set(7000.0f, fs());
        fast.set(0.3f, 30.0f, fs());                           /* follows the pick */
        slow.set(20.0f, 300.0f, fs());                         /* what is ringing */
        k_down = 1.0f - os::exp2(-1.44269504f / (0.0004f * fs()));   /* the old note out, inside the look-ahead */
        k_up = 1.0f - os::exp2(-1.44269504f / (0.003f * fs()));
        hold_len = (int)(0.08f * fs());
        glide = 1.0f / (0.25f * fs());
    }
    void knobs_changed()
    {
        thr = os::db_to_gain(os::lin(sens, -20.0f, -60.0f));
        step = 1000.0f / (swell_time * fs());
        depth.to(0.003f * fs() * mod);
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
        lfo.block(0.9f, n(), fs());
        depth.glide(glide_k());
    }
    /* the swell's gain for this sample, from what comes in */
    float swell_gain(float in)
    {
        float f = fast.tick(in), s = slow.tick(in);
        if (hold > 0) {
            hold--;
        } else if (f > thr && f > 2.0f * s) {                  /* a new note */
            swell = -step * (float)AHEAD;                      /* 0 as its pick reaches the output */
            hold = hold_len;
        }
        swell += step;
        if (swell > 1.0f) swell = 1.0f;
        float t = swell > 0.0f ? swell * swell : 0.0f;
        gain += (t - gain) * (t < gain ? k_down : k_up);
        return gain;
    }
    float sample(float in)                                      /* a mono block: the left side */
    {
        float fb = ramp(repeats), m = ramp(mix), sw = depth.at(frac()), s = lfo.next();
        float g = swell_gain(in);
        float dry = late_l[at] * g;                            /* what came in AHEAD samples ago, swelled */
        late_l[at] = in;
        if (++at == AHEAD) at = 0;
        d += (target - d) * glide;
        float e = line.read(d + sw * (1.0f + s) + 1.0f);
        line.push(dry + fb * hicut.tick(e));
        return dry - in + m * e;                               /* (the host adds in back: dry + the repeats) */
    }
    void sample(float &l, float &r)
    {
        float fb = ramp(repeats), m = ramp(mix), sw = depth.at(frac()), s = lfo.next();
        float g = swell_gain(0.5f * (l + r));
        float dl = late_l[at] * g, dr = late_r[at] * g;
        late_l[at] = l;
        late_r[at] = r;
        if (++at == AHEAD) at = 0;
        d += (target - d) * glide;
        float el = line.read(d + sw * (1.0f + s) + 1.0f), er = line.read(d + sw * (1.0f - s) + 1.0f);
        line.push(0.5f * (dl + dr) + fb * hicut.tick(el));
        l = dl - l + m * el;
        r = dr - r + m * er;
    }
};
OS_EFFECT(SwellEcho)
