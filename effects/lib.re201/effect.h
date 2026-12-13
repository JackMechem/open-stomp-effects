/* RE201: a tape echo with three playback heads, after the classic Japanese Space Echo. A loop of tape runs past a
 * record head and then three playback heads, at one, two and three times the distance: Repeat Rate is the tape's
 * speed, said as the time to head 1 (heads 2 and 3 come at twice and three times it). Mode picks which heads are
 * heard: one head for a plain echo, two or three for the galloping rhythms the unit is known for. Intensity sends the
 * heads that are heard back to the record head, so the more heads, the sooner the loop runs away into
 * self-oscillation, as on the real one; the tape's saturation keeps it from going further.
 *
 * What goes on the tape (and so every repeat, again on every pass): a low cut (the heads' weak lows), Bass and Treble
 * (shelves at 150 Hz and 3 kHz, +-10 dB), then the recording: a treble boost (pre-emphasis) into a soft saturation and
 * the matching cut after it, so loud highs squash first, and the head gap's high loss (6 kHz). Wow/Flutter: a slow
 * wobble (0.6 Hz) and a slow random drift of the tape's speed, which bend the far heads more, plus a fast flutter
 * (capstan, 7 Hz) the same on every head. Turning Repeat Rate changes the motor speed slowly, bending the pitch.
 * Sync: Own, or the tempo (tap / MIDI clock) times a note value, which sets the head spacing.
 *
 * Stereo: the heads heard are spread from left to right in order (one head: the middle). A mono block, and the
 * repeats' feedback, hear them all in the middle. The repeats are fed the mix of the two sides. The spring reverb
 * of the original is left out. */
#pragma once
#include "os/osfx.h"

struct Re201 : os::Effect<Re201> {
    static constexpr os::Info info = os::Info{"RE201", os::Kind::Delay}.id("lib.re201").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *MODES[7] = {"Head 1", "Head 2", "Head 3", "Heads 2+3", "Heads 1+2", "Heads 1+3",
                                             "Heads 1+2+3"};
    static constexpr uint8_t HEADS[7] = {1, 2, 4, 6, 3, 5, 7};    /* each mode's heads, bit 0: head 1 */
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob rate{"Repeat Rate", 40.0f, 300.0f, 125.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob intensity{"Intensity", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob volume{"Echo Volume", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob mode{"Mode", MODES, 7, 3};
    os::Knob bass{"Bass", -10.0f, 10.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -10.0f, 10.0f, 0.0f, os::Unit::dB};
    os::Knob wear{"Wow/Flutter", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    static constexpr float MAX_MS = 850.0f;                     /* head 1 at most (head 3: 2.55 s) */
    os::Ring tape;
    os::HighPass1 low_cut;
    os::Biquad bass_eq, treble_eq, emphasis, deemphasis;
    os::LowPass1 gap;
    os::Lfo wow, flutter;
    os::Noise noise;
    os::Smooth wow_depth, flutter_depth;
    float drift1 = 0.0f, drift2 = 0.0f, drift_prev = 0.0f, drift_k = 0.0f;
    float d = -1.0f, target = 0.0f, glide = 0.0f;              /* head 1's delay in samples, gliding (the motor) */
    float tg[9] = {};                                           /* each head's gain: in the loop / mono, left, right */
    float g0[9] = {}, g1[9] = {};                               /* (glided: the last block's, this block's) */
    float g[9] = {};                                            /* this sample's */
    float h[3] = {};                                            /* what the heads play now */
    bool first = true;

    void init(os::Host &host)
    {
        tape.init(host, 1u << 17);                                 /* 2.73 s */
        low_cut.set(80.0f, fs());
        emphasis.high_shelf(2500.0f, 8.0f, fs());
        deemphasis.high_shelf(2500.0f, -8.0f, fs());
        gap.set(6000.0f, fs());
        glide = 1.0f / (0.6f * fs());
        drift_k = 1.0f - os::exp2(-1.44269504f * os::two_pi * 0.8f * 32.0f / fs());   /* (per block) */
    }
    void knobs_changed()
    {
        bass_eq.low_shelf(150.0f, bass, fs());
        treble_eq.high_shelf(3000.0f, treble, fs());
        int m = mode.index(), bits = HEADS[m < 0 ? 0 : m > 6 ? 6 : m], n = 0;
        for (int k = 0; k < 3; k++) n += bits >> k & 1;
        float norm = 1.0f / (0.5f + 0.5f * (float)n);            /* more heads: louder, but not n times */
        for (int k = 0, j = 0; k < 3; k++) {
            tg[k] = tg[3 + k] = tg[6 + k] = 0.0f;
            if (!(bits >> k & 1)) continue;
            float pan = n == 1 ? 0.0f : (float)(2 * j - (n - 1)) / (float)(n - 1);   /* -1 .. 1 in order */
            tg[k] = norm;
            tg[3 + k] = norm * (pan > 0.0f ? 1.0f - 0.6f * pan : 1.0f);
            tg[6 + k] = norm * (pan < 0.0f ? 1.0f + 0.6f * pan : 1.0f);
            j++;
        }
        wow_depth.to(0.005f * wear);                            /* the speed: +-0.5 % at full */
        flutter_depth.to(0.00012f * fs() * wear);               /* +-120 us */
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
        float ms = synced(rate);
        target = (ms < MAX_MS ? ms : MAX_MS) * 0.001f * fs();
        if (d < 0.0f) d = target;
        wow.block(0.6f, n(), fs());
        flutter.block(7.0f, n(), fs());
        for (int k = 0; k < 9; k++) {                           /* a new Mode fades over, no click */
            g0[k] = first ? tg[k] : g1[k];
            g1[k] = first ? tg[k] : g1[k] + (tg[k] - g1[k]) * glide_k();
        }
        first = false;
        wow_depth.glide(glide_k());
        flutter_depth.glide(glide_k());
        drift_prev = drift2;                                    /* slow random speed drift: noise, low-passed twice */
        drift1 += (noise.next() - drift1) * drift_k;
        drift2 += (drift1 - drift2) * drift_k;
    }
    /* one sample onto the tape and off the three heads (h[]) */
    void tick(float in, float fb)
    {
        float f = frac();
        for (int k = 0; k < 3; k++) g[k] = g0[k] + (g1[k] - g0[k]) * f;
        float speed = 1.0f + wow_depth.at(f) * (0.7f * wow.next() + 35.0f * (drift_prev + (drift2 - drift_prev) * f));
        float jitter = 2.0f + flutter_depth.at(f) * flutter.next();
        d += (target - d) * glide;
        float d1 = d * speed;
        h[0] = tape.read(d1 + jitter);
        h[1] = tape.read(2.0f * d1 + jitter);
        h[2] = tape.read(3.0f * d1 + jitter);
        float rec = in + fb * (g[0] * h[0] + g[1] * h[1] + g[2] * h[2]);
        rec = treble_eq.tick(bass_eq.tick(low_cut.tick(rec)));
        rec = deemphasis.tick(os::sat(1.4f * emphasis.tick(rec)) * (1.0f / 1.4f));
        tape.push(gap.tick(rec));
    }
    float sample(float in)                                      /* a mono block: every head in the middle */
    {
        float fb = 1.1f * ramp(intensity), v = ramp(volume);
        tick(in, fb);
        return v * (g[0] * h[0] + g[1] * h[1] + g[2] * h[2]);
    }
    void sample(float &l, float &r)
    {
        float fb = 1.1f * ramp(intensity), v = ramp(volume);
        tick(0.5f * (l + r), fb);
        float f = frac();
        for (int k = 3; k < 9; k++) g[k] = g0[k] + (g1[k] - g0[k]) * f;
        l = v * (g[3] * h[0] + g[4] * h[1] + g[5] * h[2]);
        r = v * (g[6] * h[0] + g[7] * h[1] + g[8] * h[2]);
    }
};
OS_EFFECT(Re201)
