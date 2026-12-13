/* SYB5: a bass synthesizer in a stomp box: the bass's note is tracked and played again by an oscillator (saw, square
 * or pulse) through a resonant four-pole low-pass, whose cutoff follows the picking or sweeps on each note. The
 * synth follows the bass's dynamics; Direct Level mixes the bass back in. Here:
 *
 *   the note     a pitch tracker (below) finds the note played, the lowest and strongest, B0 (31 Hz) to G4 and over;
 *                the oscillator plays it, band-limited (PolyBLEP), so the low notes stay clean. Its level follows the
 *                bass's (an RMS follower over about a period of the note), and it is muted while the tracker isn't
 *                sure of a new note, so a new note never starts on the old pitch
 *   Variation    the wave and what the filter does:
 *                  Saw, Square, Pulse (a quarter-width pulse)   the filter opens with the picking: the bass's level
 *                      (attack 3 ms, release Decay) raises the cutoff by up to four octaves, evenly in dB from -45
 *                      to -15 dBFS, like an envelope filter
 *                  Saw Decay, Sqr Decay, Pulse Decay   each note opens the filter five octaves over Frequency and it
 *                      closes back to it over Decay: the classic synth-bass "blip". The sweep starts as the synth
 *                      comes in with the new note, picked or legato
 *                  Saw Rise    each note starts at Frequency and the filter opens four octaves over Decay
 *                  PWM         a pulse whose width swings between 10 and 50 % (about 1.2 times a second), the
 *                      filter opening with the picking
 *                  Saw + Sub   a saw with a square an octave down under it (the sub at half its level), Decay sweep
 *   Frequency    where the filter rests: 50 Hz to 3 kHz
 *   Resonance    the peak at the cutoff: two state-variable filters in a row (Q 0.54, and Q 0.5 to 12)
 *   Decay        30 ms to 3 s: how long the filter takes to close (or open, Saw Rise), and the release of the
 *                level that opens it in the picking modes
 *   Effect Level, Direct Level   the synth and the dry bass. Effect Level 70 % is about as loud as the bass, and
 *                Direct Level 100 % is the bass as it comes in (the synth's filter leaves it alone)
 *
 * The synth goes through a 20 Hz low cut (two poles): the made voices carry nothing under the bass's range. */
#pragma once
#include "os/osfx.h"

struct Syb5 : os::Effect<Syb5> {
    static constexpr os::Info info = os::Info{"SYB5", os::Kind::Drive}.id("lib.syb5").author("Open Stomp");
    static constexpr const char *VARIATIONS[9] = {"Saw", "Square", "Pulse", "Saw Decay", "Sqr Decay", "Pulse Decay",
                                                  "Saw Rise", "PWM", "Saw + Sub"};
    os::Knob variation{"Variation", VARIATIONS, 9, 3};
    os::Knob freq{"Frequency", 50.0f, 3000.0f, 160.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob resonance{"Resonance", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob decay{"Decay", 30.0f, 3000.0f, 300.0f, os::Unit::ms, os::Taper::Log};
    os::Knob effect{"Effect Level", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob direct{"Direct Level", 0.0f, 1.0f, 0.3f, os::Unit::Percent};

    /* the synth's make-up per variation, so that each is about as loud as the bass at Effect Level 70 % (measured on
     * a bass recording) */
    static constexpr float TRIM[9] = {1.4f, 1.4f, 1.4f, 1.6f, 1.6f, 1.6f, 1.4f, 1.4f, 1.85f};

    /* ---- the pitch tracker (the same in Micro Syn, SYB5, Octave Dlx and Multiplexer) -------------------------
     * YIN (de Cheveigne and Kawahara, 2002), cheap enough for the pedal: the bass is low-passed (two poles at
     * 700 Hz), averaged 16 samples at a time and kept at 3 kHz. For each lag from 1 to 108 samples (500 Hz down to
     * 28 Hz) the squared difference between the signal and itself that many samples ago is summed, with older
     * samples counting less (a 12 ms memory). Once a block the period is the first lag whose sum, divided by the
     * average over the shorter lags, falls under 0.2 (else the lowest), refined between lags by a parabola: the
     * lowest, strongest note's period, to a few cents. Rules on top keep the voices clean:
     *   - a pick (the highs jump to twice the most they reached in the last period or two) clears most of the
     *     memory and mutes the voices until the new note is sure: under 0.25, steady within 20 cents for a third
     *     of its period (and at least 3 blocks). That takes 10 to 55 ms (G4 to B0), about a period and a half
     *   - a note that drifts or slides is followed smoothly; a jump with no pick (legato) mutes the voices within
     *     a few milliseconds, until the new note is sure in the same way
     *   - when the period isn't clear (noise, a chord, the note dying away) the voices keep the last note
     * Like the original, it plays one note at a time: a double stop mutes it.
     * (lib.oc2 counts cycles with Schmitt triggers instead; that keeps the note's own wave, but it can't make a new
     * one, which these voices need.) */
    struct Tracker {
        static constexpr int DEC = 16;                          /* 48 kHz -> 3 kHz */
        static constexpr int MAXLAG = 108;                      /* 3,000 / 107: 28 Hz */
        static constexpr int MINLAG = 6;                        /* 500 Hz */
        static constexpr int BUF = 128;                         /* (a power of two over MAXLAG) */
        static constexpr int MAX_DEC = os::MAX_BLOCK / DEC + 1;
        float hist[2 * BUF];                                    /* the 3 kHz signal, twice: reads never wrap */
        float d[MAXLAG + 2];                                    /* the difference, lag by lag */
        float lp1, lp2, lp_a, acc, hp_y, hp_a, ef, ef_a, ref1, ref2, lam, fs, dfs;
        float hz, hz_prev, conf, raw, lhz, cand;
        int w, ph, cand_n, dis_n;
        bool pending, fresh, onset, new_note;

        void init(float fs_)
        {
            fs = fs_;
            dfs = fs / (float)DEC;
            lp_a = 1.0f - os::exp2(-os::two_pi * 700.0f / fs * 1.44269504f);
            hp_a = 1.0f - os::exp2(-os::two_pi * 200.0f / fs * 1.44269504f);
            ef_a = 1.0f - os::exp2(-1.44269504f / (0.0015f * fs));
            lam = os::exp2(-1.44269504f / (0.012f * dfs));
            reset();
        }
        void reset()
        {
            for (float &v : hist) v = 0.0f;
            for (float &v : d) v = 0.0f;
            lp1 = lp2 = acc = hp_y = ef = ref1 = ref2 = 0.0f;
            hz = hz_prev = 55.0f; lhz = os::log2(hz); conf = 1.0f; raw = cand = 0.0f;
            w = ph = cand_n = dis_n = 0;
            pending = fresh = true; onset = new_note = false;
        }
        void push(float v)                                      /* a 3 kHz sample: every lag's sum */
        {
            hist[w] = v; hist[w + BUF] = v;
            const float *p = &hist[w + BUF];
            float *dd = d;
            const float l = lam;
            for (int t = 1; t <= MAXLAG; t++) { float e = v - p[-t]; dd[t] = dd[t] * l + e * e; }
            w = (w + 1) & (BUF - 1);
        }
        void analyse()                                          /* raw (Hz) and conf (0: sure .. 1: no idea) */
        {
            float cum = 0.0f;
            for (int t = 1; t < MINLAG; t++) cum += d[t];
            int found = -1, best = -1;
            float bn = 1.0f, bd = 1.0f;                         /* the best so far: bn / bd */
            for (int t = MINLAG; t < MAXLAG; t++) {
                cum += d[t];
                float num = d[t] * (float)t;                    /* normalised: num / cum (no division) */
                if (num < 0.2f * cum) {
                    while (t + 1 < MAXLAG) {                    /* down to the dip's bottom */
                        float c2 = cum + d[t + 1];
                        if (d[t + 1] * (float)(t + 1) * cum < num * c2) { t++; cum = c2; num = d[t] * (float)t; }
                        else break;
                    }
                    found = t; bn = num; bd = cum;
                    break;
                }
                if (num * bd < bn * cum) { bn = num; bd = cum; best = t; }
            }
            int t = found >= 0 ? found : best;
            if (t < 1 || bd <= 1e-12f) { conf = 1.0f; return; }
            conf = bn / bd;
            float a = d[t - 1], b = d[t], c = d[t + 1], den = a - 2.0f * b + c;
            float off = den > 1e-20f ? os::clamp(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
            raw = dfs / ((float)t + off);
        }
        /* once a block, before the voices: hz (glide from hz_prev across the block), pending (mute the voices),
         * onset (a pick), new_note (a new note is sure) */
        void run(const float *x, int n)
        {
            hz_prev = hz;
            float dec[MAX_DEC], bm = 0.0f;
            int nd = 0;
            {
                float l1 = lp1, l2 = lp2, la = lp_a, ac = acc, hy = hp_y, ha = hp_a, e = ef;
                const float ea = ef_a;
                int p = ph;
                for (int i = 0; i < n; i++) {
                    float u = x[i];
                    float h = u - hy; hy += ha * h;             /* the highs over 200 Hz: the pick */
                    e += (h * h - e) * ea;
                    bm = e > bm ? e : bm;
                    l1 += la * (u - l1); l2 += la * (l1 - l2);
                    ac += l2;
                    if (++p >= DEC) { p = 0; dec[nd++] = ac * (1.0f / (float)DEC); ac = 0.0f; }
                }
                lp1 = l1; lp2 = l2; acc = ac; hp_y = hy; ef = e; ph = p;
            }
            for (int k = 0; k < nd; k++) push(dec[k]);
            /* a pick: the highs jump to twice the most they reached in the last period or two */
            float r0 = ref1 > ref2 ? ref1 : ref2;
            onset = bm > 2.0f * r0 + 1e-8f;
            float tau = 2.5f / hz;
            if (tau < 0.02f) tau = 0.02f;
            float rel = os::exp2(-1.44269504f * (float)n / (tau * fs));
            ref2 = ref1;
            ref1 = bm > ref1 * rel ? bm : ref1 * rel;
            if (onset) {
                pending = fresh = true; cand_n = 0;
                for (int t = 1; t <= MAXLAG; t++) d[t] *= 0.25f;   /* the old note counts less */
            }
            analyse();
            new_note = false;
            float lr = os::log2(raw > 1.0f ? raw : 1.0f);
            if (conf < 0.3f && os::abs(lr - lhz) < 0.05f && !fresh) {
                lhz += 0.3f * (lr - lhz);                       /* the same note (bends, slides): follow it */
                pending = false; cand_n = dis_n = 0;
            } else {
                bool sure = conf < 0.25f;
                if (sure && cand_n > 0 && os::abs(lr - cand) < 0.017f) cand_n++;
                else { cand_n = sure ? 1 : 0; cand = lr; }
                float need = 0.35f * fs / ((float)n * (raw > 20.0f ? raw : 20.0f));
                if (cand_n >= 3 && (float)cand_n >= need) {     /* a new note, sure and steady: jump there */
                    lhz = lr; pending = fresh = false; cand_n = dis_n = 0; new_note = true;
                } else if (conf > 0.45f || conf < 0.3f) {
                    if (++dis_n >= 2) pending = true;           /* not the note held any more: mute */
                }
            }
            hz = os::exp2(lhz);
        }
    };

    /* ---- band-limited waveforms (PolyBLEP: each jump's corner rounded over a sample either side) ---------- */
    static float blep(float t, float dt)                      /* t: the phase 0..1, dt: its step */
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    Tracker tr;
    float ph = 0, odd = 0, lfo = 0;                            /* the note's phase; the sub's flip-flop; PWM's LFO */
    float ms1 = 0, ms2 = 0, gate = 0, pick = 0;                /* the level follower, the mute, the picking level */
    float sweep = 0, g_last = 0;                               /* the decay / rise envelope; the last block's g */
    float a1 = 0, a2 = 0, b1 = 0, b2 = 0;                      /* the two filters' states */
    float hp_a = 0, hp1 = 0, hp2 = 0;
    int cur = -1;                                              /* the variation playing; changes cross a short dip */
    float sw = 1.0f;

    void init(os::Host &)
    {
        tr.init(fs());
        hp_a = 1.0f - os::exp2(-os::two_pi * 20.0f / fs() * 1.44269504f);
        reset();
    }
    void reset()
    {
        tr.reset();
        ph = odd = lfo = ms1 = ms2 = gate = pick = sweep = 0.0f;
        a1 = a2 = b1 = b2 = hp1 = hp2 = 0.0f;
        g_last = os::tan(os::pi * freq / fs());
        cur = -1; sw = 1.0f;
    }
    void run(const float *x, float *y, int n)
    {
        tr.run(x, n);
        /* a new variation: the synth dips out over four blocks (3 ms), changes, and comes back (no click) */
        const int want = variation.index();
        if (cur < 0) cur = want;
        const float sw0 = sw;
        if (want != cur) { sw -= 0.25f; if (sw <= 0.0f) { sw = 0.0f; if (sw0 <= 0.0f) cur = want; } }
        else if (sw < 1.0f) { sw += 0.25f; if (sw > 1.0f) sw = 1.0f; }
        const float dsw = sw - sw0;
        const int var = cur;
        const int filt = var <= 2 || var == 7 ? 0 : var == 6 ? 2 : 1;   /* 0: picking, 1: decay, 2: rise */
        /* each new note starts the sweep, picked or legato: when the synth comes in with it */
        if (tr.new_note) sweep = filt == 1 ? 1.0f : 0.0f;
        const float fsr = fs(), dsec = decay * 0.001f;
        /* the sweep, at the block's end: decay (1 -> 0) or rise (0 -> 1) with Decay's time constant (a third of it,
           so it is nearly done by then) */
        float kd = os::exp2(-1.44269504f * 3.0f * (float)n / (dsec * fsr));
        if (filt == 1) sweep *= kd; else if (filt == 2) sweep = 1.0f - (1.0f - sweep) * kd;
        /* the level follower, the picking level (attack 3 ms, release Decay), the mute */
        float tau = os::clamp(1.0f / tr.hz, 0.004f, 0.035f);
        float k1 = 1.0f - os::exp2(-1.44269504f / (tau * fsr)), k2 = 1.0f - os::exp2(-2.88539008f / (tau * fsr));
        float katt = 1.0f - os::exp2(-1.44269504f / (0.003f * fsr));
        float krel = 1.0f - os::exp2(-1.44269504f / (dsec * fsr));
        float kg = 1.0f - os::exp2(-1.44269504f / ((tr.pending ? 0.002f : 0.005f) * fsr));
        float gt = tr.pending ? 0.0f : 1.0f;
        /* the cutoff at the block's end (in the picking modes, from the picking level then), its g glides across
           the block */
        float lc = os::log2(freq) + (filt == 1 ? 5.0f * sweep : filt == 2 ? 4.0f * sweep : 0.0f);
        float g0 = g_last;
        if (filt == 0)                                         /* -45 .. -15 dBFS: 0 .. 4 octaves up */
            lc += 4.0f * os::clamp((os::log2(pick + 1e-9f) + 7.5f) * 0.2f, 0.0f, 1.0f);
        float fc = os::exp2(lc);
        if (fc > 12000.0f) fc = 12000.0f;
        const float g1 = os::tan(os::pi * fc / fsr);
        g_last = g1;
        const float trim = TRIM[var];
        const float kq = 2.0f - 1.92f * resonance;             /* the second filter's damping (1 / Q) */
        const float inc0 = tr.hz_prev / fsr, dinc = (tr.hz - tr.hz_prev) / fsr;
        const float E0 = effect.previous(), dE = effect - E0, D0 = direct.previous(), dD = direct - D0;
        /* PWM: the width swings 10 .. 50 % */
        float lfo0 = lfo;
        lfo += 1.2f * (float)n / fsr;
        if (lfo >= 1.0f) lfo -= 1.0f;
        float pw0 = var == 2 || var == 5 ? 0.25f : 0.3f - 0.2f * os::cos(os::two_pi * lfo0);
        float pw1 = var == 2 || var == 5 ? 0.25f : 0.3f - 0.2f * os::cos(os::two_pi * lfo);
        const bool saw = var == 0 || var == 3 || var == 6 || var == 8, sq = var == 1 || var == 4, subv = var == 8;
        float p = ph, od = odd, ma = ms1, mb = ms2, gg = gate, pk = pick, s1 = a1, s2 = a2, s3 = b1, s4 = b2;
        float h1 = hp1, h2 = hp2;
        const float ha = hp_a;
        for (int i = 0; i < n; i++) {
            float f = frac(i), in = x[i];
            /* levels */
            ma += (in * in - ma) * k1;
            float lv = os::sqrt(ma);
            mb += (lv - mb) * k2;
            pk += (lv - pk) * (lv > pk ? katt : krel);
            gg += (gt - gg) * kg;
            float amp = mb * gg * (mb * mb / (mb * mb + 1.0e-6f));
            /* the oscillator */
            float dt = inc0 + dinc * f;
            p += dt;
            if (p >= 1.0f) { p -= 1.0f; od = 1.0f - od; }
            float v;
            if (saw) {
                v = (2.0f * p - 1.0f - blep(p, dt)) * 1.7320508f;   /* (RMS 1) */
                if (subv) {
                    float ps = 0.5f * (p + od), ps2 = ps + 0.5f; if (ps2 >= 1.0f) ps2 -= 1.0f;
                    v = 0.8f * v + 0.4f * ((ps < 0.5f ? 1.0f : -1.0f) + blep(ps, 0.5f * dt) - blep(ps2, 0.5f * dt));
                }
            } else {
                float pw = sq ? 0.5f : pw0 + (pw1 - pw0) * f;
                float p2 = p + 1.0f - pw; if (p2 >= 1.0f) p2 -= 1.0f;
                v = (p < pw ? 1.0f : -1.0f) + blep(p, dt) - blep(p2, dt);
                v = (v - (2.0f * pw - 1.0f)) * (0.5f / os::sqrt(pw * (1.0f - pw)));   /* (no DC, RMS 1) */
            }
            v *= amp;
            h1 += ha * (v - h1); v -= h1; h2 += ha * (v - h2); v -= h2;
            float g = g0 + (g1 - g0) * f;
            /* two state-variable low-passes: Q 0.54 and the resonant one */
            float c1 = 1.0f / (1.0f + g * (g + 1.8478f)), c2 = g * c1, c3 = g * c2;
            float v3 = v - s2, v1 = c1 * s1 + c2 * v3, v2 = s2 + c2 * s1 + c3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            float d1 = 1.0f / (1.0f + g * (g + kq)), d2 = g * d1, d3 = g * d2;
            float u3 = v2 - s4, u1 = d1 * s3 + d2 * u3, u2 = s4 + d2 * s3 + d3 * u3;
            s3 = 2.0f * u1 - s3; s4 = 2.0f * u2 - s4;
            float syn = 2.0f * os::sat(0.5f * trim * u2);
            y[i] = syn * 1.43f * (E0 + dE * f) * (sw0 + dsw * f) + in * (D0 + dD * f);
        }
        ph = p; odd = od; ms1 = ma; ms2 = mb; gate = gg; pick = pk; a1 = s1; a2 = s2; b1 = s3; b2 = s4;
        hp1 = h1; hp2 = h2;
    }
};
OS_EFFECT(Syb5)
