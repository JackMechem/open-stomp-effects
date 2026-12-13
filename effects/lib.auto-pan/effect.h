/* Auto Pan: the sound moves from one side to the other and back, in the manner of the Boss PN-2 Tremolo/Pan in its
 * pan mode. An LFO sets where the sound sits; the two sides' levels follow a constant-power law (left = sqrt(1 - p),
 * right = sqrt(1 + p), p from -1 at the left to +1 at the right), so the sound is as loud in the middle as at the
 * sides and nothing dips as it passes.
 *
 * Wave morphs the LFO from a triangle (a steady glide from side to side) to a square (the sound jumps between the
 * sides and sits there), by steepening the triangle and clipping it; the jump never takes less than 4 ms, so it
 * doesn't click. Depth sets how far it travels: at full, all the way to each side. Sync: Own runs at Rate; Tempo
 * takes one full left-right-left cycle per Note at the pedal's tempo (tap or MIDI clock).
 *
 * Stereo: a stereo input's left side is turned by the left level and its right by the right level, so the two sides
 * stay apart. A mono block plays the left side, which pulses like a tremolo. */
#pragma once
#include "os/osfx.h"

struct AutoPan : os::Effect<AutoPan> {
    static constexpr os::Info info = os::Info{"Auto Pan", os::Kind::Mod}.id("lib.auto-pan").author("Open Stomp")
                                         .stereo();
    static constexpr const char *SYNCS[2] = {"Own", "Tempo"};
    static constexpr const char *NOTES[9] = {"1/1", "1/2", "Dotted 1/4", "1/4", "1/4 triplet", "Dotted 1/8", "1/8",
                                             "1/8 triplet", "1/16"};   /* (os::Note's order) */
    os::Knob rate{"Rate", 0.1f, 10.0f, 1.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob wave{"Wave", 0.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob sync{"Sync", SYNCS, 2, 0};
    os::Knob note{"Note", NOTES, 9, 1};

    float ph = 0.0f, inc = 0.0f;                               /* the LFO's phase (0..1) and its step per sample */
    float steep0 = 1.0f, steep1 = 1.0f, d0 = 0.0f, d1 = 0.0f;  /* steepness, depth: last block, now */

    void reset() { ph = 0.0f; }
    void block()
    {
        float hz = sync.index() == 1 ? 1000.0f / os::note_ms(bpm(), (os::Note)note.index()) : (float)rate;
        inc = hz / fs();
        /* the steepest the triangle may get: its edge (from -1 to 1) no shorter than 4 ms */
        float half = 0.5f / hz, most = half / 0.004f;
        if (most < 1.0f) most = 1.0f;
        steep0 = steep1; d0 = d1;
        steep1 = 1.0f / (1.0f - wave + wave / most);           /* 1 (a triangle) .. most (nearly a square) */
        d1 = depth;
    }
    /* where the sound sits now: -1 (left) .. 1 (right) */
    float pan()
    {
        float f = frac(), st = steep0 + (steep1 - steep0) * f, d = d0 + (d1 - d0) * f;
        ph += inc;
        if (ph >= 1.0f) ph -= 1.0f;
        float tri = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
        return d * os::clamp(st * tri, -1.0f, 1.0f);
    }
    float sample(float x) { return x * os::sqrt(1.0f - pan()); }   /* a mono block: the left side */
    void sample(float &l, float &r)
    {
        float p = pan();
        l *= os::sqrt(1.0f - p);
        r *= os::sqrt(1.0f + p);
    }
};
OS_EFFECT(AutoPan)
