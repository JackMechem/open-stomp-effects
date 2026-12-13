/* Step Filter: a bank of eight resonant band-pass filters opened one step at a time in a pattern, so a held chord
 * turns into a bubbling, rhythmic sequence of tones. Here:
 *
 *   the bank   eight band-pass filters (two-pole, unity at their peaks) at 200, 300, 450, 675 Hz, 1, 1.5, 2.2 and
 *              3.4 kHz, as on the original. Q sets how sharply each rings: 2 (soft and vocal) to 16 (whistling)
 *   Pattern    which filters are open at each step: twelve patterns of 6 to 16 steps (climbing, falling,
 *              arpeggios, pairs, chords, rhythms with rests ...). Every step starts each of its filters' envelopes
 *              again, so a filter open on two steps in a row pulses twice
 *   Rate, Sync the step clock: Own runs at Rate (1 to 25 steps a second); a note value instead follows the tempo
 *              (tap or MIDI clock): 1/4, 1/8, dotted 1/8, 1/8 triplet or 1/16 a step
 *   Envelope   each step's shape: 0 a swell that rises through the step, 50 % a gate (open the whole step), 100 % a
 *              pluck that dies away within it; every step also fades in and out over its first and last 4 %, so
 *              nothing clicks
 *   Mix        the filters against the dry guitar. The filters' loss is made up per pattern (measured on the test
 *              recording), and for Q (wider filters pass more)
 *
 * Stereo: the filters are fed the two sides' mix; the left side plays the pattern and the right side plays it upside
 * down (the lowest filter swapped with the highest, and so on), so the steps climb on one side while they fall on
 * the other. The dry sound keeps its two sides. A mono block plays the left side. */
#pragma once
#include "os/osfx.h"

struct StepFilter : os::Effect<StepFilter> {
    static constexpr os::Info info = os::Info{"Step Filter", os::Kind::Mod}.id("lib.step-filter").author("Open Stomp")
                                         .stereo();
    static constexpr const char *PATTERNS[12] = {"Rise", "Fall", "Bounce", "Arpeggio", "Pairs", "Skip", "Trill",
                                                 "Spread", "Chords", "Scatter", "Gallop", "Pulse"};
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "1/8", "1/8 Dotted", "1/8 Triplet", "1/16"};
    os::Knob pattern{"Pattern", PATTERNS, 12, 3};
    os::Knob rate{"Rate", 1.0f, 25.0f, 7.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob sync{"Sync", SYNCS, 6, 0};
    os::Knob envelope{"Envelope", 0.0f, 1.0f, 0.65f, os::Unit::Percent};
    os::Knob q{"Q", 2.0f, 16.0f, 7.0f, os::Unit::None, os::Taper::Log};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    static constexpr int NB = 8;
    static constexpr float FREQ[NB] = {200.0f, 300.0f, 450.0f, 675.0f, 1000.0f, 1500.0f, 2200.0f, 3400.0f};

    /* the patterns: each step a mask of open filters (bit 0: 200 Hz ... bit 7: 3.4 kHz; 0: a rest) */
    struct Pattern { uint8_t len; uint8_t step[16]; };
    static constexpr Pattern PAT[12] = {
        {8, {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80}},                                  /* Rise */
        {8, {0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01}},                                  /* Fall */
        {14, {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02}},   /* Bounce */
        {8, {0x01, 0x04, 0x10, 0x80, 0x10, 0x04, 0x02, 0x08}},                                  /* Arpeggio */
        {8, {0x11, 0x22, 0x44, 0x88, 0x44, 0x22, 0x11, 0x00}},                                  /* Pairs */
        {10, {0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x08, 0x40, 0x10, 0x80}},                     /* Skip */
        {8, {0x04, 0x40, 0x04, 0x40, 0x08, 0x80, 0x08, 0x80}},                                  /* Trill */
        {6, {0x81, 0x42, 0x24, 0x18, 0x24, 0x42}},                                              /* Spread */
        {8, {0x15, 0x2A, 0x54, 0xA8, 0x54, 0x2A, 0x15, 0x00}},                                  /* Chords */
        {16, {0x20, 0x02, 0x40, 0x04, 0x80, 0x01, 0x08, 0x10, 0x02, 0x40, 0x10, 0x01, 0x80, 0x04, 0x20, 0x08}},  /* Scatter */
        {8, {0x03, 0x00, 0x0C, 0x30, 0x00, 0xC0, 0x30, 0x00}},                                  /* Gallop */
        {8, {0xFF, 0x00, 0xFF, 0xFF, 0x00, 0xFF, 0x00, 0x00}},                                  /* Pulse */
    };
    /* make-up per pattern (dB, at Q 7, measured on tools/test_signal.py's recording at the default settings) */
    static constexpr float MAKEUP[12] = {15.6f, 15.6f, 15.1f, 15.7f, 13.2f, 15.7f, 15.4f, 12.6f, 11.4f, 15.7f, 14.0f, 10.3f};

    struct Bank {                                              /* the eight band-passes (b1 = 0, b2 = -b0) */
        float b0[NB] = {}, a1[NB] = {}, a2[NB] = {}, d1[NB] = {}, d2[NB] = {};
        void set(int b, float fc, float q, float fs)
        {
            os::Biquad t;
            t.bandpass(fc, q, fs);
            b0[b] = t.b0; a1[b] = t.a1; a2[b] = t.a2;
        }
        void reset() { for (int b = 0; b < NB; b++) d1[b] = d2[b] = 0.0f; }
    };
    Bank bank;
    float open_l[NB] = {}, open_r[NB] = {};                    /* this step's open filters (1 or 0) */
    os::Smooth dry, wet;
    float ph = 0.0f, inc = 0.0f;                               /* where in the step (0..1), its advance a sample */
    int step = 0, pat = 3;                                     /* (the pattern changes at the next step) */
    float att = 0.1f, dec_k = 1.0f, dec = 1.0f;                /* this step's attack (share of the step), decay */

    void knobs_changed()
    {
        for (int b = 0; b < NB; b++) bank.set(b, FREQ[b], q, fs());
        float m = mix;
        int p = pattern.index();
        if (step == 0 && ph == 0.0f) { pat = p; open(); }      /* (not started yet: begin with it) */
        float shape = os::pow10(0.35f * os::log2(shape_energy(0.65f) / shape_energy(envelope)) * 0.30103f);
        wet.to(m * shape * os::db_to_gain(MAKEUP[p] + 10.0f * 0.30103f * os::log2(q * (1.0f / 7.0f))));
        dry.to(1.0f - m);
    }
    /* the attack's share of a step, and the decay's time constant in steps (0: none), for an Envelope setting */
    static float attack_of(float e) { return e < 0.5f ? os::lin(e * 2.0f, 0.9f, 0.01f) : 0.01f; }
    static float tau_of(float e) { return e <= 0.5f ? 0.0f : os::exp_map((e - 0.5f) * 2.0f, 4.0f, 0.1f); }
    /* about the mean square of a step's shape: for keeping the loudness when Envelope moves (a third of it made up:
       plucks sound louder than their energy says) */
    static float shape_energy(float e)
    {
        float a = attack_of(e), t = tau_of(e);
        if (t == 0.0f) return a * (1.0f / 3.0f) + (1.0f - a);
        return 0.5f * t * (1.0f - os::exp2(-2.0f / t * 1.44269504f));
    }
    void reset() { bank.reset(); dry.reset(); wet.reset(); ph = 0.0f; step = 0; pat = pattern.index(); dec = 1.0f; open(); }
    void open()                                                /* the open filters for this step */
    {
        uint8_t m = PAT[pat].step[step];
        for (int b = 0; b < NB; b++) {
            open_l[b] = (m >> b) & 1u ? 1.0f : 0.0f;
            open_r[NB - 1 - b] = open_l[b];                    /* (the right: upside down) */
        }
    }
    void block()
    {
        dry.glide(glide_k()); wet.glide(glide_k());
        static constexpr os::Note NOTES[5] = {os::Note::Quarter, os::Note::Eighth, os::Note::DottedEighth,
                                              os::Note::EighthTriplet, os::Note::Sixteenth};
        int s = sync.index();
        float hz = s == 0 ? (float)rate : 1000.0f / os::note_ms(bpm(), NOTES[s - 1]);
        inc = hz / fs();
        /* the step's shape: Envelope 0..0.5 shortens the attack from 90 % of the step to 1 %; 0.5..1 adds a decay
           from none to a time constant of a tenth of the step */
        float e = envelope, tau = tau_of(e) / hz;                /* (seconds) */
        att = attack_of(e);
        dec_k = tau == 0.0f ? 1.0f : os::exp2(-1.44269504f / (tau * fs()));
    }
    /* advance the clock a sample; the step's envelope now */
    float clock()
    {
        ph += inc;
        if (ph >= 1.0f) {
            ph -= 1.0f;
            int p = pattern.index();
            if (p != pat) { pat = p; step = 0; }               /* a new pattern: from its start */
            else if (++step >= PAT[p].len) step = 0;
            dec = 1.0f;
            open();
        }
        dec *= dec_k;
        float a = ph < att ? ph / att : 1.0f;
        float end = (1.0f - ph) * 25.0f;                        /* the last 4 %: out */
        float in = ph * 25.0f;                                  /* the first 4 %: in */
        float g = a * dec;
        if (end < 1.0f) g *= end;
        if (in < 1.0f) g *= in;
        return g;
    }
    void run(const float *x, float *y, int n)                  /* a mono block: the left side */
    {
        Bank &k = bank;
        for (int i = 0; i < n; i++) {
            float g = clock(), v = x[i], w = 0.0f;
            for (int b = 0; b < NB; b++) {
                float bx = k.b0[b] * v, o = bx + k.d1[b];
                k.d1[b] = k.a1[b] * o + k.d2[b];
                k.d2[b] = k.a2[b] * o - bx;
                w += o * open_l[b];
            }
            float f = frac(i);
            y[i] = v * dry.at(f) + w * (wet.at(f) * g);
        }
    }
    void run(const float *xl, const float *xr, float *yl, float *yr, int n)
    {
        Bank &k = bank;
        for (int i = 0; i < n; i++) {
            float g = clock(), l = xl[i], r = xr[i], v = 0.5f * (l + r), wl = 0.0f, wr = 0.0f;
            for (int b = 0; b < NB; b++) {
                float bx = k.b0[b] * v, o = bx + k.d1[b];
                k.d1[b] = k.a1[b] * o + k.d2[b];
                k.d2[b] = k.a2[b] * o - bx;
                wl += o * open_l[b];
                wr += o * open_r[b];
            }
            float f = frac(i), d = dry.at(f), w = wet.at(f) * g;
            yl[i] = l * d + wl * w;
            yr[i] = r * d + wr * w;
        }
    }
};
OS_EFFECT(StepFilter)
