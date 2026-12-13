/* Multi Tap: rhythmic patterns of echoes, after the pattern mode of a well-known boutique multi-delay. One line is read
 * by up to five taps at fixed shares of Time, each with its own level and place in the stereo field, so every note
 * comes back as a little rhythm: even sixteenths, triplets, a gallop, a 3-3-2, a swell, a bouncing ball. Repeats feeds
 * the line back from Time itself, so the whole pattern comes round again, each time one Repeats step down.
 *
 * Patterns (taps as shares of Time; Time is the whole pattern, so Sync on 1/4 fits it in a beat):
 *   Even 4      1/4, 2/4, 3/4, 1 (falling)            Triplets    1/3, 2/3, 1
 *   Gallop      1/2, 3/4, 1                           Rev Gallop  1/4, 1/2, 1
 *   3-3-2       3/8, 6/8, 1                           Swell       1/4, 2/4, 3/4, 1 (rising)
 *   Bounce      0.4, 0.64, 0.8, 0.9, 0.96 (ever closer and softer, like a bouncing ball)
 *   Shuffle     2/3, 1
 * A new Pattern fades over from the old one in 30 ms; a new Time glides. The line is fed through a low cut (60 Hz)
 * and Filter, a high cut from 1 kHz to 16 kHz, so later rounds get darker. Sync: Own, or the tempo (tap / MIDI clock)
 * times a note value, which sets the pattern's length.
 *
 * Stereo: each tap has its place, left to right, which Spread widens (0: all in the middle; the left side is then the
 * mono sound). A mono block plays every tap in the middle. The line is fed the mix of the two sides. */
#pragma once
#include "os/osfx.h"

struct MultiTap : os::Effect<MultiTap> {
    static constexpr os::Info info = os::Info{"Multi Tap", os::Kind::Delay}.id("lib.multi-tap").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr int NP = 8, NT = 5;
    struct Pattern { int n; float at[NT], level[NT], pan[NT]; };
    static constexpr Pattern PATTERNS[NP] = {
        {4, {0.25f, 0.5f, 0.75f, 1.0f}, {0.9f, 0.75f, 0.62f, 0.52f}, {-1.0f, 1.0f, -0.5f, 0.5f}},
        {3, {0.333333333f, 0.666666667f, 1.0f}, {0.9f, 0.72f, 0.6f}, {-1.0f, 1.0f, 0.0f}},
        {3, {0.5f, 0.75f, 1.0f}, {0.9f, 0.7f, 0.65f}, {-1.0f, 1.0f, 0.0f}},
        {3, {0.25f, 0.5f, 1.0f}, {0.9f, 0.7f, 0.65f}, {-1.0f, 1.0f, 0.0f}},
        {3, {0.375f, 0.75f, 1.0f}, {0.9f, 0.72f, 0.6f}, {-1.0f, 1.0f, 0.0f}},
        {4, {0.25f, 0.5f, 0.75f, 1.0f}, {0.25f, 0.42f, 0.62f, 0.85f}, {-1.0f, 1.0f, -0.5f, 0.5f}},
        {5, {0.4f, 0.64f, 0.8f, 0.9f, 0.96f}, {0.9f, 0.68f, 0.5f, 0.38f, 0.28f}, {-0.8f, 0.8f, -0.6f, 0.6f, 0.0f}},
        {2, {0.666666667f, 1.0f}, {0.9f, 0.7f}, {-1.0f, 1.0f}},
    };
    static constexpr const char *NAMES[NP] = {"Even 4", "Triplets", "Gallop", "Rev Gallop", "3-3-2", "Swell", "Bounce",
                                              "Shuffle"};
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 20.0f, 2000.0f, 600.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob pattern{"Pattern", NAMES, NP, 2};
    os::Knob repeats{"Repeats", 0.0f, 0.95f, 0.3f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob spread{"Spread", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob filter{"Filter", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    os::DelayLine line;
    os::LowPass1 hicut, locut;
    float d = -1.0f, target = 0.0f, glide = 0.0f;
    int cur = -1, old = 0;                                      /* the pattern playing, the one fading out */
    float fade = 1.0f, fade_step = 0.0f;                        /* 0..1: the new pattern's share */
    float gl[NT] = {}, gr[NT] = {};                             /* the taps' left and right gains (Spread) */
    float tl = 0.0f, tr = 0.0f, tm = 0.0f, fbtap = 0.0f;        /* this sample's taps: left, right, mono; Time's */

    void init(os::Host &host)
    {
        line.init(host, (int)(2.0f * fs()) + 8);                /* 2 s */
        locut.set(60.0f, fs());
        glide = 1.0f / (0.25f * fs());
        fade_step = 1.0f / (0.03f * fs());
    }
    static int clampi(int i, int hi) { return i < 0 ? 0 : i > hi ? hi : i; }
    void knobs_changed()
    {
        hicut.set(os::exp_map(filter, 1000.0f, 16000.0f), fs());
        int p = clampi(pattern.index(), NP - 1);
        if (cur < 0) cur = p;
        if (p != cur) { old = cur; cur = p; fade = 0.0f; }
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
        target = (ms < 20.0f ? 20.0f : ms > 2000.0f ? 2000.0f : ms) * 0.001f * fs();
        if (d < 0.0f) d = target;
    }
    /* one pattern's taps, scaled by w, added to tl / tr / tm */
    void taps(const Pattern &p, float w, float sp)
    {
        for (int k = 0; k < p.n; k++) {
            float v = line.tapf(1.0f + d * p.at[k]) * p.level[k] * w;
            float pan = p.pan[k] * sp;
            tm += v;
            tl += v * (pan > 0.0f ? 1.0f - pan : 1.0f);
            tr += v * (pan < 0.0f ? 1.0f + pan : 1.0f);
        }
    }
    void tick(float in, float fb)
    {
        d += (target - d) * glide;
        float sp = spread.value();
        tl = tr = tm = 0.0f;
        if (fade < 1.0f) {                                      /* a new pattern: fading over */
            fade += fade_step;
            if (fade > 1.0f) fade = 1.0f;
            taps(PATTERNS[old], 1.0f - fade, sp);
        }
        taps(PATTERNS[cur], fade, sp);
        fbtap = line.tapf(1.0f + d);
        line.in(locut.hp(hicut.tick(in + fb * fbtap)));
    }
    float sample(float in)                                      /* a mono block: every tap in the middle */
    {
        float fb = ramp(repeats), m = ramp(mix);
        tick(in, fb);
        return tm * m;
    }
    void sample(float &l, float &r)
    {
        float fb = ramp(repeats), m = ramp(mix);
        tick(0.5f * (l + r), fb);
        l = tl * m;
        r = tr * m;
    }
};
OS_EFFECT(MultiTap)
