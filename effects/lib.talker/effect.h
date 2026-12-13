/* Talker: an envelope-driven vowel filter that makes the guitar talk. Each pick opens the sound from one vowel to
 * another ("oo-ah", "you-ee", ...) and it closes again as the note dies.
 *
 *   envelope   the guitar's level, rectified and followed with its own rise (Attack) and fall (Decay) times
 *   Sensitivity   where the vowel is: the level in dB over a threshold (-10 dBFS at 0, down to -60 dBFS at 100 %),
 *              across 24 dB, is the position 0..1 from the voice's first vowel to its second. A pick opens it and
 *              the vowel returns as the note dies away; at 0 nothing moves. Below 0 the sweep runs the other way:
 *              it rests on the second vowel and a pick moves it to the first
 *   formants   a voice's vowel is three resonances, as a voice's mouth and throat make them: three band-pass
 *              filters (TPT state-variable, unity at their peaks) in parallel, each with its own level. Their
 *              frequencies glide in even steps of pitch between the two vowels' values (an adult voice's, from
 *              the classic vowel measurements), their bandwidths fixed at 110, 150 and 220 Hz; their levels move
 *              too. Retuned every 8 samples; a change of Voice glides over a few ms
 *   Voice      the pair of vowels: Oo-Ah, Oo-Ee, Oh-Ee, Ee-Ah, Ah-Ee, Oo-Eh, Uh-Ae, Ah-Oo
 *   Blend, Level   the vowel filter against the dry guitar, and the output (0 dB: about as loud as bypass; the
 *              filter's loss is made up per voice) */
#pragma once
#include "os/osfx.h"

struct Talker : os::Effect<Talker> {
    static constexpr os::Info info = os::Info{"Talker", os::Kind::Drive}.id("lib.talker").author("Open Stomp");
    static constexpr const char *VOICES[8] = {"Oo-Ah", "Oo-Ee", "Oh-Ee", "Ee-Ah", "Ah-Ee", "Oo-Eh", "Uh-Ae", "Ah-Oo"};
    os::Knob voice{"Voice", VOICES, 8, 0};
    os::Knob sens{"Sensitivity", -1.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob attack{"Attack", 1.0f, 200.0f, 12.0f, os::Unit::ms, os::Taper::Log};
    os::Knob decay{"Decay", 30.0f, 2000.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob blend{"Blend", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob level{"Level", -12.0f, 12.0f, 0.0f, os::Unit::dB};

    /* vowels: F1, F2, F3 (Hz) and the levels of F2 and F3 against F1 (as gains) */
    struct Vowel { float f[3], g[3]; };
    enum { OO, OH, AH, EH, EE, UH, AE };
    static constexpr Vowel VOWELS[7] = {
        {{300.0f, 870.0f, 2240.0f}, {1.0f, 0.40f, 0.10f}},     /* oo (boot) */
        {{570.0f, 840.0f, 2410.0f}, {1.0f, 0.70f, 0.10f}},     /* oh (bought) */
        {{730.0f, 1090.0f, 2440.0f}, {1.0f, 0.60f, 0.13f}},    /* ah (father) */
        {{530.0f, 1840.0f, 2480.0f}, {1.0f, 0.40f, 0.25f}},    /* eh (bet) */
        {{270.0f, 2290.0f, 3010.0f}, {1.0f, 0.30f, 0.32f}},    /* ee (beet) */
        {{640.0f, 1190.0f, 2390.0f}, {1.0f, 0.55f, 0.15f}},    /* uh (but) */
        {{660.0f, 1720.0f, 2410.0f}, {1.0f, 0.50f, 0.22f}},    /* ae (bat) */
    };
    static constexpr uint8_t PAIRS[8][2] = {{OO, AH}, {OO, EE}, {OH, EE}, {EE, AH}, {AH, EE}, {OO, EH}, {UH, AE}, {AH, OO}};
    /* make-up per voice (dB, measured on tools/test_signal.py's recording at the default settings) */
    static constexpr float MAKEUP[8] = {9.4f, 9.3f, 9.8f, 9.5f, 9.8f, 10.1f, 9.5f, 9.5f};
    static constexpr float BW[3] = {110.0f, 150.0f, 220.0f};
    static constexpr int STEP = 8;                             /* samples between retunings */

    struct Band {                                              /* a TPT state-variable band-pass, unity at its peak */
        float bw = 110.0f, k = 1, a1 = 1, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
        void set(float fc, float fs)
        {
            float g = os::tan(os::pi * fc / fs), q = fc / bw;
            k = 1.0f / (q < 0.7f ? 0.7f : q);                  /* (a fixed bandwidth: Q = fc / bw) */
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        float tick(float x)
        {
            float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            return k * v1;
        }
    };

    Band band[3];
    os::Envelope env;
    os::Smooth wet, dry;
    /* the two vowels (log2 of the frequencies, and the levels): where the knob says, and where they are now (they
     * glide, so a change of Voice doesn't click) */
    float ta[3] = {}, tb[3] = {}, tga[3] = {}, tgb[3] = {};
    float la[3] = {}, lb[3] = {}, ga[3] = {}, gb[3] = {};
    float thr = 0.0f, inv_range = 1.0f / 24.0f;
    bool flip = false, jump = true;

    void init(os::Host &) { for (int j = 0; j < 3; j++) band[j].bw = BW[j]; }
    void reset() { for (Band &b : band) b.s1 = b.s2 = 0.0f; env.env = 0.0f; wet.reset(); dry.reset(); jump = true; }
    void knobs_changed()
    {
        int v = voice.index();
        const Vowel &a = VOWELS[PAIRS[v][0]], &b = VOWELS[PAIRS[v][1]];
        for (int j = 0; j < 3; j++) {
            ta[j] = os::log2(a.f[j]); tb[j] = os::log2(b.f[j]);
            tga[j] = a.g[j]; tgb[j] = b.g[j];
        }
        float s = sens;
        flip = s < 0.0f;
        thr = -10.0f - 50.0f * os::abs(s);                     /* dBFS where the sweep starts */
        env.set(attack, decay, fs());
        float out = os::db_to_gain(level), m = blend;
        wet.to(out * m * os::db_to_gain(MAKEUP[v]));
        dry.to(out * (1.0f - m));
    }
    void block()
    {
        wet.glide(glide_k()); dry.glide(glide_k());
        float k = jump ? 1.0f : 0.25f;                         /* (a Voice change: over a few ms) */
        jump = false;
        for (int j = 0; j < 3; j++) {
            la[j] += (ta[j] - la[j]) * k; lb[j] += (tb[j] - lb[j]) * k;
            ga[j] += (tga[j] - ga[j]) * k; gb[j] += (tgb[j] - gb[j]) * k;
        }
    }
    void run(const float *x, float *y, int n)
    {
        for (int i0 = 0; i0 < n; i0 += STEP) {
            int i1 = i0 + STEP < n ? i0 + STEP : n;
            /* where the vowel is: from the envelope at the start of these samples */
            float p = os::clamp((os::gain_to_db(env.env + 1e-6f) - thr) * inv_range, 0.0f, 1.0f);
            if (flip) p = 1.0f - p;
            float g[3];
            for (int j = 0; j < 3; j++) {
                band[j].set(os::exp2(la[j] + (lb[j] - la[j]) * p), fs());
                g[j] = ga[j] + (gb[j] - ga[j]) * p;
            }
            for (int i = i0; i < i1; i++) {
                float v = x[i];
                env.tick(v);
                float f = frac(i);
                float talk = g[0] * band[0].tick(v) + g[1] * band[1].tick(v) + g[2] * band[2].tick(v);
                y[i] = talk * wet.at(f) + v * dry.at(f);
            }
        }
    }
};
OS_EFFECT(Talker)
