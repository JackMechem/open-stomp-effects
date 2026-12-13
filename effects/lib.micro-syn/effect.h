/* Micro Syn: an analog-style bass synthesizer. Four voices, mixed on sliders like the original's, through a resonant
 * filter that sweeps from one frequency to another each time a note is played. Here:
 *
 *   the note     a pitch tracker (below) finds the note played, the lowest and strongest, B0 (31 Hz) to G4 and over,
 *                and the voices are made at that pitch, band-limited (PolyBLEP), so the low notes stay clean
 *   Sub Octave   a square wave an octave under the note: a flip-flop on the square below, toggled every cycle
 *   Bass         the bass itself
 *   Voice        an octave over the note: the rounded, buzzy wave of a full-wave rectifier (arches, twice a cycle),
 *                made at the tracked pitch rather than by rectifying, so it doesn't fall apart on low notes
 *   Square       a square wave at the note, the original's fuzz-square voice
 *                The made voices follow the bass's level (an RMS follower over about a period of the note) and are
 *                muted while the tracker isn't sure of a new note, so a new note never starts on the old pitch
 *   the filter   all four voices go through a resonant low-pass (two poles, a state-variable filter). On each new
 *                note, picked or legato, its cutoff sweeps from Start to Stop (60 Hz to 6 kHz each, evenly in pitch),
 *                then stays at Stop until the next note: Start under Stop sweeps up ("wow"), over it sweeps down. A
 *                pick sets it back to Start at once, and the sweep runs as the voices come in with the new note.
 *                Rate is how fast: 3 s (0 %) to 15 ms (100 %) for the whole sweep. Resonance: Q 0.5 to 10, a peak at
 *                the cutoff that whistles as it sweeps; the filter passes the lows at full level at any setting, so
 *                the bottom stays
 *   output       a soft limiter keeps resonant peaks in hand. With the defaults it is about as loud as the block
 *                switched off
 *
 * The original's Attack Delay (a slow fade-in of the voices) is left out to keep to eight knobs. */
#pragma once
#include "os/osfx.h"

struct MicroSyn : os::Effect<MicroSyn> {
    static constexpr os::Info info = os::Info{"Micro Syn", os::Kind::Drive}.id("lib.micro-syn").author("Open Stomp");
    os::Knob sub{"Sub Octave", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob bass{"Bass", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob voice{"Voice", 0.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob square{"Square", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob start_f{"Start", 0.0f, 1.0f, 0.15f, os::Unit::Percent};
    os::Knob stop_f{"Stop", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob rate{"Rate", 0.0f, 1.0f, 0.4f, os::Unit::Percent};
    os::Knob resonance{"Resonance", 0.0f, 1.0f, 0.6f, os::Unit::Percent};

    static constexpr float OUT = 1.6f;                         /* the make-up: the defaults about as loud as the
                                                                  block switched off, on a bass recording */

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
    float ph = 0, odd = 0;                                     /* the note's phase 0..1; the sub's flip-flop: 0 / 1 */
    float ms1 = 0, ms2 = 0, gate = 0;                          /* the level follower, the voices' mute */
    float sweep = 1.0f, g_last = 0.1f, ic1 = 0, ic2 = 0;       /* the filter: where in its sweep, its state */
    float hp_a = 0, hp1 = 0, hp2 = 0;                         /* the made voices' low cut (20 Hz, two poles) */
    int wait = 0;                                              /* samples the sweep waits for the new note */

    void init(os::Host &)
    {
        tr.init(fs());
        hp_a = 1.0f - os::exp2(-os::two_pi * 20.0f / fs() * 1.44269504f);
        reset();
    }
    void reset()
    {
        tr.reset();
        ph = odd = ms1 = ms2 = gate = hp1 = hp2 = 0.0f; sweep = 1.0f; ic1 = ic2 = 0.0f; wait = 0;
        g_last = cutoff_g(1.0f);
    }
    float cutoff_g(float s) const                              /* the filter's g (tan(pi fc / fs)) at sweep s */
    {
        float k = start_f + (stop_f - start_f) * s;            /* evenly in pitch */
        float fc = 60.0f * os::exp2(6.64385619f * k);          /* 60 Hz .. 6 kHz */
        return os::tan(os::pi * fc / fs());
    }
    void run(const float *x, float *y, int n)
    {
        tr.run(x, n);
        /* a pick sets the filter back to Start, where it waits for the new note (at most 60 ms); the sweep runs
           from there as the voices come in. A new note played legato starts it too */
        if (tr.onset) { sweep = 0.0f; wait = (int)(0.06f * fs()); }
        if (tr.new_note) { sweep = 0.0f; wait = 0; }
        float g0 = sweep <= 0.0f ? cutoff_g(0.0f) : g_last;
        float secs = 3.0f * os::exp2(-7.64385619f * rate);     /* the whole sweep: 3 s .. 15 ms */
        if (wait > 0) wait -= n;
        else sweep += (float)n / (secs * fs());
        if (sweep > 1.0f) sweep = 1.0f;
        float g1 = cutoff_g(sweep);
        g_last = g1;
        /* the level follower: about a period of the note (4 to 35 ms), then half that again */
        float tau = os::clamp(1.0f / tr.hz, 0.004f, 0.035f);
        float k1 = 1.0f - os::exp2(-1.44269504f / (tau * fs())), k2 = 1.0f - os::exp2(-2.88539008f / (tau * fs()));
        float kg = 1.0f - os::exp2(-1.44269504f / ((tr.pending ? 0.002f : 0.005f) * fs()));   /* (mute 2 ms, back 5) */
        float gt = tr.pending ? 0.0f : 1.0f;
        float inc0 = tr.hz_prev / fs(), dinc = (tr.hz - tr.hz_prev) / fs();
        float p = ph, od = odd, a = ms1, b = ms2, gg = gate, s1 = ic1, s2 = ic2, h1 = hp1, h2 = hp2;
        const float ha = hp_a;
        const float S0 = sub.previous(), dS = sub - S0, B0 = bass.previous(), dB = bass - B0;
        const float V0 = voice.previous(), dV = voice - V0, Q0 = square.previous(), dQ = square - Q0;
        const float k0 = 2.0f - 1.9f * resonance.previous(), dk = -1.9f * (resonance - resonance.previous());
        for (int i = 0; i < n; i++) {
            float f = frac(i), in = x[i];
            float S = S0 + dS * f, B = B0 + dB * f, V = V0 + dV * f, Q = Q0 + dQ * f, k = k0 + dk * f;
            /* the level and the mute */
            a += (in * in - a) * k1;
            b += (os::sqrt(a) - b) * k2;
            gg += (gt - gg) * kg;
            float amp = b * gg * (b * b / (b * b + 1.0e-6f));  /* (and a soft gate under -60 dBFS) */
            /* the voices */
            float dt = inc0 + dinc * f;
            p += dt;
            if (p >= 1.0f) { p -= 1.0f; od = 1.0f - od; }
            float p2 = p + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
            float sq = (p < 0.5f ? 1.0f : -1.0f) + blep(p, dt) - blep(p2, dt);
            float ps = 0.5f * (p + od), ps2 = ps + 0.5f; if (ps2 >= 1.0f) ps2 -= 1.0f;
            float sb = (ps < 0.5f ? 1.0f : -1.0f) + blep(ps, 0.5f * dt) - blep(ps2, 0.5f * dt);
            float q = p + p; if (q >= 1.0f) q -= 1.0f;
            float arch = (4.0f * q * (1.0f - q) - 0.6666667f) * 3.35f;
            float v = amp * (S * sb + Q * sq + V * arch);
            h1 += ha * (v - h1); v -= h1; h2 += ha * (v - h2); v -= h2;   /* (20 Hz: B0's sub is 15 Hz) */
            float m = v + B * in;
            /* the filter (TPT state-variable low-pass), its cutoff gliding across the block */
            float g = g0 + (g1 - g0) * f;
            float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            float v3 = m - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            y[i] = 2.0f * os::sat(0.5f * OUT * v2);
        }
        ph = p; odd = od; ms1 = a; ms2 = b; gate = gg; ic1 = s1; ic2 = s2; hp1 = h1; hp2 = h2;
    }
};
OS_EFFECT(MicroSyn)
