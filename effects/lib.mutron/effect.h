/* Mutron: the classic envelope filter of funk (a Mu-Tron III): a resonant state-variable filter whose frequency
 * is set by light. The playing level lights an LED, and photocells beside it tune the filter, so each note sweeps
 * it with the photocells' own rubbery, slightly lazy movement: the "bwow" and "quack" of funk bass.
 *
 *   Gain      the input gain, -15 to +15 dB: how far the playing sweeps the filter. Driven hard, the input stage
 *             clips softly, as the original does when its overload light comes on; the output is scaled back by
 *             the same gain, so Gain changes the sweep and the grit, not the loudness
 *   envelope  the signal rectified and followed (3 ms up, 30 ms down) drives the LED; the photocells' conductance
 *             follows the level to the power 1.2 (a photocell's power law, 0.8, on the LED driver's own curve,
 *             which barely lights for soft playing and then quickly more), rising in about 8 ms and falling in
 *             about 50 ms when fully lit, slower as it darkens (about 240 ms near dark): the original's sluggish,
 *             vocal return. The filter's frequency is proportional to that conductance (the photocells are the filter's
 *             tuning resistors)
 *   Range     Lo sweeps 110 Hz to 1.6 kHz (the bass setting), Hi 300 Hz to 4.4 kHz
 *   Drive     Up: a note sweeps the filter up from the bottom of the range; Down: down from the top
 *   Peak      the resonance, Q 0.7 to 14. The filter's integrators saturate softly (the op-amps' limits), so a
 *             high Peak squelches instead of whistling
 *   Mode      the filter's output: LP (low-pass: the fundamental stays, the top opens and closes), BP (band-pass:
 *             the vocal quack), HP (high-pass: thin and wiry)
 *   Mix, Level   the filter against the dry signal (not on the original: blend some dry in to keep the low end
 *             under BP and HP), and the output, -12 to +12 dB. At 0 dB about as loud as the block switched off;
 *             each Mode's loss or gain over Peak is made up (a table, measured on a bass recording: BP and HP
 *             thin a bass out, so they get a lot of it, and on a guitar they play louder)
 *
 * The filter is Zavalishin's trapezoidal (TPT) state-variable filter, retuned every sample (its tan from a short
 * series: the range ends below fs / 10). */
#pragma once
#include "os/osfx.h"

struct Mutron : os::Effect<Mutron> {
    static constexpr os::Info info = os::Info{"Mutron", os::Kind::Drive}.id("lib.mutron").author("Open Stomp");
    static constexpr const char *MODES[3] = {"LP", "BP", "HP"};
    static constexpr const char *RANGES[2] = {"Lo", "Hi"};
    static constexpr const char *DRIVES[2] = {"Up", "Down"};
    os::Knob gain{"Gain", 0.0f, 1.0f, 0.5f};
    os::Knob peak{"Peak", 0.0f, 1.0f, 0.6f};
    os::Knob mode{"Mode", MODES, 3, 0};
    os::Knob range{"Range", RANGES, 2, 0};
    os::Knob drive{"Drive", DRIVES, 2, 0};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob level{"Level", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    static constexpr float LO[2] = {110.0f, 300.0f}, HI[2] = {1600.0f, 4400.0f};
    static constexpr float CLIP = 1.5f;                        /* where the input stage starts to clip */
    static constexpr float REF = 0.35f;                        /* the followed level that lights the LED fully */
    /* make-up (dB) per Mode at Peak 0, 1/4, 1/2, 3/4, 1, measured on a bass recording at the default settings: LP
     * by its RMS, BP and HP by their loudness (BS.1770's weighting: a thinned bass sounds louder than its RMS) */
    static constexpr float MAKEUP[3][5] = {{0.11f, -0.09f, -0.22f, -0.33f, -0.47f},
                                           {14.52f, 12.53f, 10.63f, 8.76f, 7.10f},
                                           {19.72f, 15.92f, 12.70f, 10.02f, 7.91f}};

    os::Envelope led;
    os::Smooth g_in, wet, dry, k_res, lo_hz, span;
    os::Smooth w_lp, w_bp, w_hp;                               /* the three outputs' shares (glided: a change of
                                                                  Mode crossfades) */
    float s1 = 0.0f, s2 = 0.0f;                                /* the filter's integrators */
    float cell = 0.0f, k_up = 0.0f, k_dn = 0.0f, w_scale = 0.0f;

    void init(os::Host &)
    {
        led.set(3.0f, 30.0f, fs());
        k_up = 1.0f - os::exp2(-1.44269504f / (0.008f * fs()));
        k_dn = 1.0f - os::exp2(-1.44269504f / (0.060f * fs()));
        w_scale = os::pi / fs();
    }
    void reset()
    {
        s1 = s2 = 0.0f; cell = 0.0f; led.env = 0.0f;
        g_in.reset(); wet.reset(); dry.reset(); k_res.reset(); lo_hz.reset(); span.reset();
        w_lp.reset(); w_bp.reset(); w_hp.reset();
    }
    void knobs_changed()
    {
        int m = mode.index();
        int r = range.index();
        bool down = drive.index() == 1;
        float q = 0.7f * os::exp2(peak * 4.32192809f);         /* 0.7 .. 14 */
        k_res.to(1.0f / q);
        g_in.to(os::db_to_gain(os::lin(gain, -15.0f, 15.0f)));
        /* the frequency: lo_hz + span * conductance (Down: from the top, span negative) */
        lo_hz.to(down ? HI[r] : LO[r]);
        span.to(down ? LO[r] - HI[r] : HI[r] - LO[r]);
        float t[5];
        for (int i = 0; i < 5; i++) t[i] = MAKEUP[m][i];
        float mk = os::db_to_gain(os::table(t, peak));
        w_lp.to(m == 0 ? mk : 0.0f); w_bp.to(m == 1 ? mk : 0.0f); w_hp.to(m == 2 ? mk : 0.0f);
        wet.to(os::db_to_gain(level) * mix);
        dry.to(os::db_to_gain(level) * (1.0f - mix));
    }
    void block()
    {
        float k = glide_k();
        g_in.glide(k); wet.glide(k); dry.glide(k); k_res.glide(k); lo_hz.glide(k); span.glide(k);
        w_lp.glide(k); w_bp.glide(k); w_hp.glide(k);
    }
    void run(const float *x, float *y, int n)
    {
        const float ku = k_up, kd = k_dn, ws = w_scale, inv_ref = 1.0f / REF;
        for (int i = 0; i < n; i++) {
            float f = frac(i), gi = g_in.at(f), k = k_res.at(f);
            /* the input stage: gain, soft clipping when driven hard, scaled back */
            float v = gi * x[i];
            float in = os::sat(v * (1.0f / CLIP)) * CLIP / gi;
            /* the LED and the photocells */
            float e = led.tick(v) * inv_ref;
            float target = e > 1e-6f ? os::exp2(1.2f * os::log2(e)) : 0.0f;
            target = target > 1.2f ? 1.2f : target;
            cell += (target - cell) * (target > cell ? ku : kd * (0.25f + cell));   /* slower as it darkens */
            /* the filter, tuned by the cells */
            float fc = lo_hz.at(f) + span.at(f) * (cell > 1.0f ? 1.0f : cell);
            float w = ws * fc, g = w * (1.0f + w * w * (0.33333333f + 0.13333333f * w * w));   /* tan(w) */
            float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            float v3 = in - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = os::sat(2.0f * v1 - s1);                      /* (the op-amps' limits) */
            s2 = 2.0f * v2 - s2;
            float o = v2 * w_lp.at(f) + v1 * w_bp.at(f) + (in - k * v1 - v2) * w_hp.at(f);
            y[i] = o * wet.at(f) + x[i] * dry.at(f);
        }
    }
};
OS_EFFECT(Mutron)
