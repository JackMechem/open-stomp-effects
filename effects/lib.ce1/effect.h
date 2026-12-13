/* CE1: a chorus and vibrato in the manner of the Boss CE-1 Chorus Ensemble, the Roland JC-120's chorus in a box,
 * with its preamp. Three stages:
 *
 *   Preamp    Level sets the gain into a transistor stage (-12 .. +12 dB). At noon it only rounds the peaks a
 *             little and adds a touch of even harmonics; turned up it thickens and compresses, as the CE-1 does
 *             when it is used as a boost, and it gets louder too.
 *   BBD       one bucket-brigade line, with its input and output filters (two-pole low-passes at 7 kHz) and its
 *             headroom (a soft saturation). Its delay swings around 4.5 ms on a rounded triangle LFO.
 *   Mode      Chorus: the LFO runs at a fixed, slow 0.7 Hz and Intensity sets how far the delay swings (up to
 *             2.5 ms each way); the delayed signal is mixed with the dry one, in equal parts. Vibrato: only the
 *             delayed signal is heard, so the pitch itself wobbles; Rate (0.5 .. 10 Hz) and Depth (up to 2 ms each
 *             way) set the LFO. Rate and Depth do nothing in Chorus mode, Intensity nothing in Vibrato.
 *
 * Stereo, as the CE-1's two outputs: in Chorus mode the left is the dry signal plus the line read on the LFO's
 * swing, the right the dry signal plus the line read on the opposite swing, so the two pitches drift apart across
 * the speakers and meet again in the middle. Vibrato plays the same on both sides. The line is fed the two sides'
 * mix; a stereo input's two sides stay apart in the dry path. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct Ce1 : os::Effect<Ce1> {
    static constexpr os::Info info = os::Info{"CE1", os::Kind::Mod}.id("lib.ce1").author("Open Stomp")
                                         .warm(15).stereo();
    static constexpr const char *MODES[2] = {"Chorus", "Vibrato"};
    os::Knob mode{"Mode", MODES, 2, 0};
    os::Knob intensity{"Intensity", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob rate{"Rate", 0.5f, 10.0f, 5.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob level{"Level", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    static constexpr float CHORUS_HZ = 0.7f, BASE_MS = 4.5f;
    static constexpr float CHORUS_MIX = 0.7f;                  /* dry and delayed alike (level-matched) */
    static constexpr float DRIVE = 1.6f;                       /* the preamp: volts at the transistor per unit in */

    os::Ring line;
    os::Lfo lfo;
    os::Biquad in_lp, out_a, out_b;                            /* the BBD's anti-alias and reconstruction filters */
    os::DcBlock dc_l, dc_r;                                    /* (the preamp's even harmonics bring a little DC) */
    os::Smooth swing, dry, wet, gain;                          /* (glided: a mode change doesn't click) */
    float base = 0.0f, hz = CHORUS_HZ;

    void init(os::Host &h)
    {
        line.init(h, 1024);                                    /* 21 ms */
        in_lp.lowpass(7000.0f, 0.707f, fs());
        out_a.lowpass(7000.0f, 0.707f, fs());
        out_b.lowpass(7000.0f, 0.707f, fs());
        lfo.wave = os::Wave::Triangle;
        base = BASE_MS * 0.001f * fs();
    }
    void reset()
    {
        line.clear();
        in_lp.reset(); out_a.reset(); out_b.reset();
        dc_l.reset(); dc_r.reset();
        lfo.ph = 0.0f;
        swing.reset(); dry.reset(); wet.reset(); gain.reset();
    }
    void block()
    {
        bool vib = mode.index() == 1;
        hz = vib ? (float)rate : CHORUS_HZ;
        swing.to((vib ? 2.0f * depth : 2.5f * intensity) * 0.001f * fs());
        dry.to(vib ? 0.0f : CHORUS_MIX);
        wet.to(vib ? 1.0f : CHORUS_MIX);
        gain.to(os::db_to_gain(level));
        swing.glide(glide_k()); dry.glide(glide_k()); wet.glide(glide_k()); gain.glide(glide_k());
        lfo.block(hz, n(), fs());
    }
    /* the transistor stage: soft, a little lopsided (even harmonics), then back to unity gain for small signals */
    float preamp(float x, float g, os::DcBlock &dc) const
    {
        float v = DRIVE * g * x;
        return dc.tick(os::asym_clip(v, 0.5f, 0.35f, 0.85f) * (1.0f / DRIVE));
    }
    /* the rounded triangle: the LFO's corners softened, as the CE-1's own is */
    float lfo_now() { float t = lfo.next(); return t * (1.5f - 0.5f * t * t); }
    float sample(float x)                                      /* a mono block: the left side */
    {
        float f = frac(), sw = swing.at(f), dr = dry.at(f), we = wet.at(f), g = gain.at(f);
        float p = preamp(x, g, dc_l), s = lfo_now();
        line.push(os::sat(in_lp.tick(p)));
        float a = out_a.tick(line.read(base + sw * s));
        return dr * p + we * a;
    }
    void sample(float &l, float &r)
    {
        float f = frac(), sw = swing.at(f), dr = dry.at(f), we = wet.at(f), g = gain.at(f);
        float pl = preamp(l, g, dc_l), pr = preamp(r, g, dc_r), s = lfo_now();
        line.push(os::sat(in_lp.tick(0.5f * (pl + pr))));
        float a = out_a.tick(line.read(base + sw * s));
        /* Chorus: the right reads the opposite swing; Vibrato (dry 0): the same swing, so both sides wobble
           together. The two cross over with the dry level as a mode change glides. */
        float k = dr * (1.0f / CHORUS_MIX);                    /* 1 in Chorus, 0 in Vibrato */
        float b = out_b.tick(line.read(base - sw * s * (2.0f * k - 1.0f)));
        l = dr * pl + we * a;
        r = dr * pr + we * b;
    }
};
OS_EFFECT(Ce1)
