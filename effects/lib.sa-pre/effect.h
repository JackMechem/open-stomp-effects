/* SA Pre: an all-analogue amp-in-a-box preamp (a guitar SansAmp): the sound of a driven tube amp's preamp, from
 * edge-of-breakup to thick lead, with three amp voices and the amp's EQ. No speaker cabinet: put a cab after it.
 *
 *   Amp       the voice, each its own input filtering, gain and clipping:
 *               Tweed       loose and warm: the lows from 70 Hz, the mids lifted around 700 Hz, the least gain
 *               British     tight and crunchy: the lows from 120 Hz, a 1 kHz push, more gain
 *               California  thick and bright for leads: the low mids scooped at 600 Hz, the highs lifted, the
 *                           most gain
 *   Drive     the gain into the first stage, 0 to 40 dB on top of the voice's own (-8, -2 and +4 dB)
 *   2 stages  each a triode-like stage: it clips softly where the grid starts to conduct and harder where the
 *             valve cuts off, so the clipping is lopsided and warm (even harmonics); a coupling cap (150 Hz) and the
 *             valve's Miller capacitance (8 kHz) between them. The second stage turns the signal over, so its
 *             clipping leans the other way
 *   Bass      +-12 dB, a shelf at 120 Hz
 *   Treble    +-12 dB, a shelf at 2.5 kHz
 *   Presence  +-10 dB at 5 kHz: the bite of the amp's top end
 *   output    an output transformer's band (60 Hz to 9 kHz), then Level: at noon about as loud as the block switched
 *             off, whatever Drive is (a table per voice, measured on the test recording), -15 to +15 dB around it
 *
 * The two stages run at 4x, with IIR half-band filters (below). */
#pragma once
#include "os/osfx.h"

struct SaPre : os::Effect<SaPre> {
    static constexpr os::Info info = os::Info{"SA Pre", os::Kind::Drive}.id("lib.sa-pre").author("Open Stomp");
    static constexpr const char *AMPS[3] = {"Tweed", "British", "California"};
    os::Knob level{"Level", 0.0f, 1.0f, 0.5f};
    os::Knob drive{"Drive", 0.0f, 1.0f, 0.5f};
    os::Knob bass{"Bass", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob presence{"Presence", -10.0f, 10.0f, 0.0f, os::Unit::dB};
    os::Knob amp{"Amp", AMPS, 3, 1};

    /* the voices: input high-pass, a peak (Hz, dB), a treble shelf (dB at 2.5 kHz), gain (dB), second stage gain */
    struct Voice { float hp, peak_hz, peak_db, shelf_db, gain_db, stage2; };
    static constexpr Voice VOICES[3] = {{70.0f, 700.0f, 4.0f, 0.0f, -8.0f, 3.0f},
                                        {120.0f, 1000.0f, 6.0f, 1.0f, -2.0f, 4.0f},
                                        {90.0f, 600.0f, -3.0f, 4.0f, 4.0f, 8.0f}};
    /* dB to add at Drive 0, 1/4, 1/2, 3/4, 1 (per voice), so that Level at noon matches the block switched off */
    static constexpr float LOUDNESS[3][5] = {{-2.81f, -11.74f, -16.90f, -18.87f, -19.56f},
                                             {-11.57f, -16.83f, -19.04f, -19.81f, -20.10f},
                                             {-15.81f, -18.68f, -19.84f, -20.28f, -20.46f}};

    /* ---- 4x oversampling: two 2x steps, each a pair of all-pass chains (a polyphase IIR half-band filter: the
     * classic elliptic design, as in Laurent de Soras' HIIR; coefficients worked out for these two steps).
     * 48 -> 96 kHz: 6 all-passes, flat to 20 kHz, -75 dB from 28 kHz; 96 -> 192 kHz: 3, -64 dB from 76 kHz. Its
     * phase isn't linear, which a fuzz doesn't mind, and it costs a fraction of a long FIR. */
    template <int N> struct Allpasses {                        /* first-order all-passes in z^-2, alternating paths */
        float s[N + 2] = {};                                   /* s[i]: section i's last input (= i - 2's output) */
        float path(const float *c, float x, int p)
        {
            int i = p;
            for (; i < N; i += 2) { float y = c[i] * (x - s[i + 2]) + s[i]; s[i] = x; x = y; }
            s[i] = x;                                          /* (the path's last output) */
            return x;
        }
        void up(const float *c, float x, float &a, float &b) { a = path(c, x, 0); b = path(c, x, 1); }
        float down(const float *c, float early, float late) { return 0.5f * (path(c, late, 0) + path(c, early, 1)); }
    };
    struct Oversample {
        static constexpr float C1[6] = {0.066691630f, 0.235677025f, 0.441964767f, 0.634402038f, 0.795088604f, 0.932599892f};
        static constexpr float C2[3] = {0.100660052f, 0.364796481f, 0.746955542f};
        Allpasses<6> u1, d1;
        Allpasses<3> u2, d2;
        template <class F> void run(float *w, int n, F f)
        {
            for (int i = 0; i < n; i++) {
                float a, b, p0, p1, p2, p3;
                u1.up(C1, w[i], a, b);
                u2.up(C2, a, p0, p1);
                u2.up(C2, b, p2, p3);
                p0 = f(p0); p1 = f(p1); p2 = f(p2); p3 = f(p3);
                float e = d2.down(C2, p0, p1);                /* (in this order: one filter, in time) */
                float l = d2.down(C2, p2, p3);
                w[i] = d1.down(C1, e, l);
            }
        }
    };

    /* the two stages at 4x */
    struct Valves {
        os::HighPass1 couple;
        os::LowPass1 miller;
        float stage2 = 4.0f;
        static float triode(float v) { return os::asym_clip(v, 0.35f, 0.6f, 0.75f); }   /* (soft up, harder down) */
        float tick(float v)
        {
            float a = miller.tick(couple.tick(triode(v)));
            return -triode(-stage2 * a);                       /* (inverted: leans the other way) */
        }
    };

    os::HighPass1 in_hp, out_hp;
    os::Biquad voice_peak, voice_shelf, eq_bass, eq_treble, eq_presence;
    os::LowPass1 out_lp;
    Oversample up;
    Valves v;
    os::DcBlock dc;
    os::Smooth gain, out;
    int at = -1;

    void init(os::Host &)
    {
        float f4 = 4.0f * fs();
        v.couple.set(150.0f, f4);
        v.miller.set(8000.0f, f4);
        out_hp.set(60.0f, fs());
        out_lp.set(9000.0f, fs());
    }
    void knobs_changed()
    {
        int a = amp.index();
        const Voice &vc = VOICES[a];
        if (a != at) {
            in_hp.set(vc.hp, fs());
            voice_peak.peak(vc.peak_hz, 0.8f, vc.peak_db, fs());
            voice_shelf.high_shelf(2500.0f, vc.shelf_db, fs());
            v.stage2 = vc.stage2;
            at = a;
        }
        eq_bass.low_shelf(120.0f, bass, fs());
        eq_treble.high_shelf(2500.0f, treble, fs());
        eq_presence.peak(5000.0f, 0.7f, presence, fs());
        gain.to(os::db_to_gain(vc.gain_db + os::lin(drive, 0.0f, 40.0f)));
        float table[5];
        for (int i = 0; i < 5; i++) table[i] = LOUDNESS[a][i];
        out.to(os::db_to_gain(os::lin(level, -15.0f, 15.0f) + os::table(table, drive)));
    }
    void block() { gain.glide(glide_k()); out.glide(glide_k()); }
    void run(const float *x, float *y, int n)
    {
        float w[os::MAX_BLOCK];
        for (int i = 0; i < n; i++) w[i] = voice_shelf.tick(voice_peak.tick(in_hp.tick(x[i]))) * gain.at(frac(i));
        Valves &k = v;
        up.run(w, n, [&k](float s) { return k.tick(s); });
        for (int i = 0; i < n; i++) {
            float s = eq_presence.tick(eq_treble.tick(eq_bass.tick(dc.tick(w[i]))));
            y[i] = out_lp.tick(out_hp.tick(s)) * out.at(frac(i));
        }
    }
};
OS_EFFECT(SaPre)
