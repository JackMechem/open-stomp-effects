/* Mod Onety 1: eleven modulations in one effect, after the Electro-Harmonix Mod 11 (a Modulation Type knob, Mode button,
 * Depth, Rate and Volume/Color). EHX publishes no algorithms, so each type is built from what the pedal is documented
 * to do and from how its classic is made, not from its code. 
 *
 * Seven knobs, because the build script allows no more: Type, Mode, Depth, Rate, Volume, Color and Mix.
 *
 *   Type     the pedal's 11-way rotary switch: Trem, Harmony, Vibrato, Uni, Chorus, Rotary, Flange, TZF, Phase, Pitch,
 *            Filter
 *     Trem      the volume moves: gain 1 - Depth x the wave
 *     Harmony   a harmonic tremolo: the lows (below 700 Hz) and the highs move against each other
 *     Vibrato   the pitch moves: one delay tap swept 1 .. 7 ms, all wet
 *     Uni       the Uni-Vibe: four all-pass stages swept 150 Hz .. 3.4 kHz, half dry
 *     Chorus    two delay taps (10 and 14 ms, a quarter turn apart) swept, with the dry signal
 *     Rotary    the rotating speaker: the highs (the horn) and the lows (the drum) each get the doppler and the
 *               swell of a spinner, the drum at 70 % of the horn's speed
 *     Flange    a delay swept 0.6 .. 4.6 ms with feedback, half dry
 *     TZF       the through-zero flanger: the dry signal delayed 3 ms, the wet swept 0.2 .. 5.8 ms across it, so
 *               they pass through each other
 *     Phase     four all-pass stages swept 300 Hz .. 2.4 kHz with feedback, half dry
 *     Pitch     a pitch shifter (43 ms window) with a gentle vibrato over its output
 *     Filter    a resonant low-pass swept 250 Hz .. 4 kHz
 *   Depth    its job depends on Type, as on the pedal: the depth or intensity for Trem, Harmony, Vibrato, Uni and
 *            Chorus; the balance of the drum and the horn for Rotary; the feedback (up to 85 %) for Flange, TZF and
 *            Phase; the centre pitch shift (-1 .. +1 octave, noon is none) the modulation moves around for Pitch;
 *            the resonance for Filter
 *   Rate     0.05 .. 10 Hz: the wave's speed (the pedal's tap tempo is not modeled)
 *   Mode     the pedal's mode button, which gives each type two or three modes. Every type has the
 *            same three: Normal, Env Rate (the rate runs from a quarter to double as you play harder) and Env Depth
 *            (the depth follows the level)
 *   Volume   the output, -15 to +15 dB (not matched between types)
 *   Color    tilts the highs of the result: down, they fall (to 20 % at the top); noon is flat; up, they rise 6 dB
 *   Mix      how much of the effect against the dry signal; at full it is each type as described above
 *
 * The momentary mode and the tap tempo are not modeled. The wave is a sine made from a triangle. Every range, delay,
 * crossover and stage frequency here is this model's choice; what Color does, and Mix as a knob (the pedal has it
 * in a submenu), are this model's reading of the documentation. */
#pragma once
#include "os/osfx.h"

struct Mod11 : os::Effect<Mod11> {
    static constexpr os::Info info = os::Info{"Mod Onety 1", os::Kind::Mod}.id("buckstab.mod11").author("buckstab");
    static constexpr const char *TYPES[11] = {"Trem", "Harmony", "Vibrato", "Uni", "Chorus", "Rotary", "Flange", "TZF",
                                              "Phase", "Pitch", "Filter"};
    static constexpr const char *MODES[3] = {"Normal", "Env Rate", "Env Depth"};
    os::Knob type{"Type", TYPES, 11, 4};
    os::Knob mode{"Mode", MODES, 3, 0};
    os::Knob depth{"Depth", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob rate{"Rate", 0.05f, 10.0f, 1.5f, os::Unit::Hz, os::Taper::Log};
    os::Knob volume{"Volume", 0.0f, 1.0f, 0.5f};
    os::Knob color{"Color", 0.0f, 1.0f, 0.5f};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    static constexpr float ENV_SENS = 3.0f;                              /* the envelope's gain: full at about -10 dBFS */
    static constexpr float XO_HARMONY_HZ = 700.0f, XO_ROTARY_HZ = 800.0f;
    static constexpr float FB_MAX = 0.85f;                               /* Flange, TZF: the feedback at Depth full */
    static constexpr float PHASE_FB_MAX = 0.8f;
    static constexpr float UNI_LO = 150.0f, UNI_OCT = 4.5f, PHASE_LO = 300.0f, PHASE_OCT = 3.0f;   /* 150 .. 3.4 k, 300 .. 2.4 k */
    static constexpr float UNI_MULT[4] = {1.0f, 1.7f, 2.9f, 5.0f}, PHASE_MULT[4] = {1.0f, 1.6f, 2.6f, 4.2f};
    static constexpr float FILT_LO = 250.0f, FILT_OCT = 4.0f;            /* 250 Hz .. 4 kHz */
    static constexpr float COLOR_HZ = 3000.0f;

    os::DelayLine dl;                                                    /* 25 ms, shared by the types that delay */
    os::Ring pring;
    os::Shifter shift;
    os::Envelope env;
    os::LowPass1 xo_harmony, xo_horn, xo_drum, color_hp;                 /* (color_hp: its high part is used) */
    os::LowPass1 ap[4];                                                  /* the all-pass stages (their coefficients are set live) */
    os::Smooth depth_s, mix_s, color_g, out;                             /* (color_g holds gain - 1) */
    float ph = 0.0f, ph_d = 0.0f, rate_hz = 1.5f;                        /* the wave's phase; the drum's phase; its speed */
    float last = 0.0f, svf_low = 0.0f, svf_band = 0.0f;                  /* the phaser's feedback; the filter's state */
    int type_idx = 4, mode_idx = 0;

    static float tri(float p) { return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }      /* -1 to 1 */
    static float smooth(float v) { return v * (1.5f - 0.5f * v * v); }                       /* a triangle made round */
    float ms(float t) const { return t * 0.001f * os::Effect<Mod11>::fs(); }

    void init(os::Host &h)
    {
        dl.init(h, (int)(0.025f * fs()) + 8);
        pring.init(h, 4096);
        shift.set(1.0f, 2048.0f);
        env.set(5.0f, 120.0f, fs());
        xo_harmony.set(XO_HARMONY_HZ, fs());
        xo_horn.set(XO_ROTARY_HZ, fs());
        xo_drum.set(XO_ROTARY_HZ, fs());
        color_hp.set(COLOR_HZ, fs());
    }
    void reset()                                                         /* (switched on again) */
    {
        xo_harmony.reset(); xo_horn.reset(); xo_drum.reset(); color_hp.reset();
        for (int s = 0; s < 4; s++) ap[s].reset();
        pring.clear();
        depth_s.reset(); mix_s.reset(); color_g.reset(); out.reset();
        env.env = 0.0f;
        last = svf_low = svf_band = 0.0f;
    }
    void knobs_changed()
    {
        type_idx = type.index();
        mode_idx = mode.index();
        float dv = os::lin(depth, 0.0f, 1.0f);
        depth_s.to(dv);
        mix_s.to(os::lin(mix, 0.0f, 1.0f));
        float tc = os::lin(color, -1.0f, 1.0f);
        color_g.to(tc < 0.0f ? 0.8f * tc : tc);                          /* down: highs to 20 %; up: +6 dB */
        out.to(os::db_to_gain(os::lin(volume, -15.0f, 15.0f)));
        if (type_idx == 9) shift.set(os::exp2((dv - 0.5f) * 2.0f), 2048.0f);   /* Pitch: the centre, -1 .. +1 octave */
    }
    void block()
    {
        rate_hz = rate;
        depth_s.glide(glide_k()); mix_s.glide(glide_k()); color_g.glide(glide_k()); out.glide(glide_k());
    }
    float allpass4(float in, float f0, const float (&mult)[4])           /* four swept all-passes: 2 x low-pass - in */
    {
        float xx = in;
        for (int s = 0; s < 4; s++) {
            float w = os::two_pi * f0 * mult[s] / fs();
            ap[s].a = w / (1.0f + w);
            xx = 2.0f * ap[s].tick(xx) - xx;
        }
        return xx;
    }
    /* the effect at full Mix: v the input, d the Depth now, lfo the wave (-1 .. 1), u it as 0 .. 1, lfo_q the wave a
     * quarter turn on, lfo_d the drum's */
    float effect(float v, float d, float lfo, float u, float lfo_q, float lfo_d)
    {
        switch (type_idx) {
        case 0:                                                          /* Trem */
            return v * (1.0f - d * u);
        case 1: {                                                        /* Harmony */
            float lows = xo_harmony.tick(v), highs = v - lows;
            return lows * (1.0f - d * u) + highs * (1.0f - d * (1.0f - u));
        }
        case 2:                                                          /* Vibrato */
            dl.in(v);
            return dl.tapf(ms(4.0f + 3.0f * d * lfo));
        case 3: {                                                        /* Uni */
            float wet = allpass4(v, UNI_LO * os::exp2(UNI_OCT * u), UNI_MULT);
            return v + 0.5f * d * (wet - v);
        }
        case 4: {                                                        /* Chorus */
            float dm = 0.5f + 3.0f * d;
            dl.in(v);
            return 0.5f * v + 0.35f * (dl.tapf(ms(10.0f + dm * lfo)) + dl.tapf(ms(14.0f + dm * lfo_q)));
        }
        case 5: {                                                        /* Rotary */
            dl.in(v);
            float th = dl.tapf(ms(1.5f + 0.6f * lfo)), td = dl.tapf(ms(2.0f + 0.2f * lfo_d));
            float horn = th - xo_horn.tick(th), drum = xo_drum.tick(td);
            float gh = 2.0f * d, gd = 2.0f * (1.0f - d);
            gh = gh > 1.5f ? 1.5f : gh;
            gd = gd > 1.5f ? 1.5f : gd;
            return horn * gh * (0.75f + 0.25f * lfo) + drum * gd * (0.9f + 0.1f * lfo_d);
        }
        case 6: {                                                        /* Flange */
            float wet = dl.tapf(ms(0.6f + 4.0f * u));
            dl.in(v + FB_MAX * d * wet);
            return 0.5f * (v + wet);
        }
        case 7: {                                                        /* TZF */
            float dry = dl.tapf(ms(3.0f)), wet = dl.tapf(ms(3.0f + 2.8f * lfo));
            dl.in(v + FB_MAX * d * wet);
            return 0.5f * (dry + wet);
        }
        case 8: {                                                        /* Phase */
            float wet = allpass4(v + PHASE_FB_MAX * d * last, PHASE_LO * os::exp2(PHASE_OCT * u), PHASE_MULT);
            last = wet;
            return 0.5f * (v + wet);
        }
        case 9:                                                          /* Pitch */
            pring.push(v);
            dl.in(shift.tick(pring));
            return dl.tapf(ms(4.0f + 1.5f * lfo));
        default: {                                                       /* Filter: a state-variable low-pass */
            float fc = FILT_LO * os::exp2(FILT_OCT * u);
            float f = os::two_pi * fc / fs();
            f = f > 1.2f ? 1.2f : f;
            float q = 1.2f - 1.1f * d;                                   /* the damping: Q from 0.8 to 10 */
            svf_low += f * svf_band;
            float high = v - svf_low - q * svf_band;
            svf_band += f * high;
            return svf_low * (0.5f + 0.5f * q);
        }
        }
    }
    void run(const float *x, float *y, int n)
    {
        for (int i = 0; i < n; i++) {
            float k = frac(i), v = x[i];
            float e = env.tick(v) * ENV_SENS;
            e = e > 1.0f ? 1.0f : e;
            float r = rate_hz * (mode_idx == 1 ? 0.25f + 1.75f * e : 1.0f);
            float d = depth_s.at(k) * (mode_idx == 2 ? 0.15f + 0.85f * e : 1.0f);
            ph += r / fs();
            if (ph >= 1.0f) ph -= 1.0f;
            ph_d += 0.7f * r / fs();
            if (ph_d >= 1.0f) ph_d -= 1.0f;
            float q = ph + 0.25f;
            if (q >= 1.0f) q -= 1.0f;
            float lfo = smooth(tri(ph));
            float fx = effect(v, d, lfo, 0.5f + 0.5f * lfo, smooth(tri(q)), smooth(tri(ph_d)));
            float m = v + mix_s.at(k) * (fx - v);
            y[i] = (m + color_g.at(k) * color_hp.hp(m)) * out.at(k);
        }
    }
};
OS_EFFECT(Mod11)