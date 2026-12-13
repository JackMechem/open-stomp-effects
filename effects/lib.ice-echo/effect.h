/* Ice Echo: a delay whose repeats are cut into slices and played back pitch-shifted, an octave up by default: glassy,
 * sparkling, harp-like echoes. After the ice mode of a well-known boutique multi-delay. The shifting is in the loop,
 * so with Repeats every round climbs (or falls) another Interval, stacking into a shimmering cascade; Blend mixes the
 * sliced, shifted repeats with plain ones.
 *
 * The slicer: what goes into the line (the guitar plus the fed-back repeats) is kept in a short buffer. Every Slice
 * (20 to 250 ms) a read head starts a new slice, reading that buffer at Interval times the speed, for three quarters
 * of the slice, then is silent for the last quarter. Each slice fades in and out over 4 ms (or a fifth of it, if
 * shorter). One head, never two at once: no crossfade where two heads' phases fight, so even an octave is steady in
 * pitch (os::Shifter's two crossfading heads waver there), and the gaps are what make it sound sliced. Going up, a
 * slice starts far enough back that the head never overtakes the newest sample; going down, it starts at the newest
 * and falls behind. Slice and Interval take effect at the next slice.
 *
 * Timing: a slice comes out on average half its read span late, so the plain part is read that much late too, and
 * the line is read that much early: repeats land on Time (a long Slice with a big Interval can make the shortest
 * Times a little longer). The slicer is fed through a low cut (80 Hz) and a high cut (6 kHz, three poles), on
 * every round, which keeps the climbing octaves from turning shrill and from folding over the top of the band. Sync: Own, or the tempo (tap / MIDI clock) times a note value.
 *
 * Stereo: the slices take turns, one leaning left (1.4 / 0.6), the next right, so the sparkle jumps from side to side;
 * the plain repeats are on both sides. A mono block plays every slice in the middle. The line is fed the mix of the
 * two sides, and fed back from the mix of the two lines (the same sound a mono block feeds back). */
#pragma once
#include "os/osfx.h"

struct IceEcho : os::Effect<IceEcho> {
    static constexpr os::Info info = os::Info{"Ice Echo", os::Kind::Delay}.id("lib.ice-echo").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr const char *INTERVALS[8] = {"-Octave", "-5th", "-4th", "+3rd", "+4th", "+5th", "+Octave",
                                                 "+Oct+5th"};
    static constexpr float RATIO[8] = {0.5f, 0.667419927f, 0.749153538f, 1.25992105f, 1.33483985f, 1.49830708f, 2.0f,
                                       2.99661415f};
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 60.0f, 1500.0f, 450.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob repeats{"Repeats", 0.0f, 0.95f, 0.4f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 0.45f, os::Unit::Percent};
    os::Knob interval{"Interval", INTERVALS, 8, 6};
    os::Knob slice{"Slice", 20.0f, 250.0f, 90.0f, os::Unit::ms, os::Taper::Log};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    os::Ring buf;                                               /* what goes into the line, for the slicer */
    os::DelayLine left, right;                                  /* the repeats (a mono block: left alone) */
    os::LowPass1 hicut, locut;
    os::Biquad alias;                                           /* (with hicut: what a shift up would fold over) */
    float d = -1.0f, target = 0.0f, glide = 0.0f;
    /* the slice playing: its place t (samples), its active length a, fade x, ratio r, first lag; which side */
    float t = 0.0f, a = 1.0f, inv_x = 1.0f, r = 1.0f, lag0 = 2.0f, period = 1.0f;
    float side_l = 1.0f, side_r = 1.0f;
    bool odd = false;
    float comp = -1.0f, comp_target = 0.0f;                     /* the slices' average lateness (glided) */
    float el = 0.0f, er = 0.0f;                                 /* the lines' outputs now */

    void init(os::Host &host)
    {
        buf.init(host, 32768);                                  /* 0.68 s: a 250 ms slice at an octave and a fifth */
        int len = (int)(1.5f * fs()) + 8;
        left.init(host, len);
        right.init(host, len);
        hicut.set(6000.0f, fs());
        alias.lowpass(6000.0f, 0.7071f, fs());
        locut.set(80.0f, fs());
        glide = 1.0f / (0.25f * fs());
        t = 1e9f;                                               /* (a slice starts at once) */
    }
    float ratio_now() const { int i = interval.index(); return RATIO[i < 0 ? 0 : i > 7 ? 7 : i]; }
    void knobs_changed()
    {
        float rr = ratio_now();
        float act = 0.75f * slice * 0.001f * fs();
        comp_target = 2.0f + 0.5f * (rr > 1.0f ? rr - 1.0f : 1.0f - rr) * act;
        if (comp < 0.0f) comp = comp_target;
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
        target = (ms < 60.0f ? 60.0f : ms > 1500.0f ? 1500.0f : ms) * 0.001f * fs();
        if (d < 0.0f) d = target;
    }
    void new_slice()
    {
        t = 0.0f;
        period = slice * 0.001f * fs();
        a = 0.75f * period;
        float x = 0.004f * fs();
        if (x > 0.2f * a) x = 0.2f * a;
        inv_x = 1.0f / x;
        r = ratio_now();
        lag0 = r > 1.0f ? 2.0f + (r - 1.0f) * a : 2.0f;         /* up: start far enough back */
        odd = !odd;
        side_l = odd ? 0.6f : 1.4f;
        side_r = 2.0f - side_l;
    }
    /* one sample in: returns the slice (before the side gains) and the plain part, both into the line */
    void slicer(float s, float &ice, float &plain)
    {
        buf.push(s);
        comp += (comp_target - comp) * 0.001f;
        plain = buf.read(comp);
        if (t >= period) new_slice();
        float w = 0.0f;
        if (t < a) {
            w = t * inv_x;
            float down = (a - t) * inv_x;
            w = w < down ? w : down;
            w = w > 1.0f ? 1.0f : w;
        }
        float lag = lag0 + (1.0f - r) * t;                       /* (up: shrinking to 2; down: growing from 2) */
        ice = w > 0.0f ? buf.read(lag) * w : 0.0f;
        t += 1.0f;
    }
    float read_at() const { float p = d - comp; return p > 1.0f ? p : 1.0f; }
    float sample(float in)                                      /* a mono block: every slice in the middle */
    {
        float fb = ramp(repeats), m = ramp(mix), b = ramp(blend);
        d += (target - d) * glide;
        el = left.tapf(read_at());
        float ice, plain;
        slicer(locut.hp(alias.tick(hicut.tick(in + fb * el))), ice, plain);
        left.in(plain + b * (ice - plain));
        return el * m;
    }
    void sample(float &l, float &r_)
    {
        float fb = ramp(repeats), m = ramp(mix), b = ramp(blend);
        d += (target - d) * glide;
        float p = read_at();
        el = left.tapf(p);
        er = right.tapf(p);
        float ice, plain;
        slicer(locut.hp(alias.tick(hicut.tick(0.5f * (l + r_) + fb * 0.5f * (el + er)))), ice, plain);
        float base = plain + b * (ice - plain);                  /* (the mix: what a mono block feeds) */
        float lean = b * ice * (side_l - 1.0f);                  /* one side up, the other down by as much */
        left.in(base + lean);
        right.in(base - lean);
        l = el * m;
        r_ = er * m;
    }
};
OS_EFFECT(IceEcho)
