/* Octave Dlx: a bass octave pedal, a thick voice an octave under the note mixed with the dry bass, with two voicing
 * switches for the octave: Growl (more upper harmonics and mids, so it cuts through) and Girth (more low end). Here:
 *
 *   the note     a pitch tracker (below) finds the note played, the lowest and strongest, B0 (31 Hz) to G4 and over
 *   the octave   a square wave at half the note's frequency (a flip-flop on the note's cycles, made band-limited with
 *                PolyBLEP), rounded off by a low-pass that follows the note (two poles at six times the octave's
 *                frequency, at least 250 Hz), so it sounds alike all over the neck. It follows the bass's level (an
 *                RMS follower over about a period of the note) and is muted while the tracker isn't sure of a new
 *                note, so a new note never starts an octave under the old one. A 20 Hz low cut (two poles): the
 *                octave of B0 is 15 Hz
 *   Growl        the low-pass opens to 14 times the octave's frequency (at least 800 Hz), a +8 dB peak at 700 Hz
 *                brings up the mids, and the voice is driven into a soft clipper: gritty and growling, it cuts
 *                through a mix
 *   Girth        +7 dB under 110 Hz (a shelf): the octave's fundamental, bigger and rounder
 *   Dry, Oct     the dry bass and the octave. Dry 80 % is as loud as the block switched off; Oct 80 % is about as
 *                loud as the dry bass, with either voicing
 *
 * The switches glide (about 20 ms), so pressing one mid-note doesn't click. Distinct from OC2 (lib.oc2), which
 * flips the polarity of the guitar's own filtered wave: this octave is a new wave at the tracked pitch, the square
 * of an analog divider, voiced. */
#pragma once
#include "os/osfx.h"

struct OctaveDlx : os::Effect<OctaveDlx> {
    static constexpr os::Info info = os::Info{"Octave Dlx", os::Kind::Drive}.id("lib.octave-dlx").author("Open Stomp");
    static constexpr const char *SWITCH[2] = {"Off", "On"};
    os::Knob dry{"Dry", 0.0f, 1.0f, 0.8f, os::Unit::Percent};
    os::Knob oct{"Oct", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob growl{"Growl", SWITCH, 2, 0};
    os::Knob girth{"Girth", SWITCH, 2, 0};

    /* the octave's make-up: plain, Growl, Girth, both (measured on a bass recording: about as loud as the dry bass
     * at Oct 80 %) */
    static constexpr float TRIM[4] = {2.45f, 0.78f, 1.15f, 0.39f};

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
    os::Biquad mid, shelf;
    os::Smooth gw, gr, mk;                                     /* Growl, Girth (0 .. 1, gliding), the make-up */
    float ph = 0, odd = 0, ms1 = 0, ms2 = 0, gate = 0;
    float hp_a = 0, hp1 = 0, hp2 = 0, lp1 = 0, lp2 = 0, lp_a = 0;

    void init(os::Host &)
    {
        tr.init(fs());
        hp_a = 1.0f - os::exp2(-os::two_pi * 20.0f / fs() * 1.44269504f);
        mid.peak(700.0f, 0.8f, 8.0f, fs());
        shelf.low_shelf(110.0f, 7.0f, fs());
        reset();
    }
    void reset()
    {
        tr.reset(); mid.reset(); shelf.reset();
        ph = odd = ms1 = ms2 = gate = hp1 = hp2 = lp1 = lp2 = 0.0f;
        gw.reset(); gr.reset(); mk.reset();
        lp_a = 0.0f;
    }
    void block()
    {
        gw.to((float)growl.index()); gr.to((float)girth.index());
        mk.to(TRIM[growl.index() + 2 * girth.index()]);
        float k = 1.0f - os::exp2(-1.44269504f * (float)n() / (0.02f * fs()));   /* (the switches glide: 20 ms) */
        gw.glide(k); gr.glide(k); mk.glide(k);
    }
    void run(const float *x, float *y, int n)
    {
        tr.run(x, n);
        const float fsr = fs();
        /* the low-pass that follows the note: 6 (plain) to 14 (Growl) times the octave's frequency, and at least
           250 Hz (800 Hz), so that low notes keep the harmonics that carry their pitch */
        float wgl = (float)gw, fc = 0.5f * tr.hz * (6.0f + 8.0f * wgl), fmin = 250.0f + 550.0f * wgl;
        if (fc < fmin) fc = fmin;
        float la = 1.0f - os::exp2(-os::two_pi * fc / fsr * 1.44269504f);
        float la0 = lp_a > 0.0f ? lp_a : la;
        lp_a = la;
        float tau = os::clamp(1.0f / tr.hz, 0.004f, 0.035f);
        float k1 = 1.0f - os::exp2(-1.44269504f / (tau * fsr)), k2 = 1.0f - os::exp2(-2.88539008f / (tau * fsr));
        float kg = 1.0f - os::exp2(-1.44269504f / ((tr.pending ? 0.002f : 0.004f) * fsr));
        float gt = tr.pending ? 0.0f : 1.0f;
        const float inc0 = tr.hz_prev / fsr, dinc = (tr.hz - tr.hz_prev) / fsr;
        const float D0 = dry.previous() * 1.25f, dD = dry * 1.25f - D0, O0 = oct.previous(), dO = oct - O0;
        float p = ph, od = odd, a = ms1, b = ms2, gg = gate, h1 = hp1, h2 = hp2, l1 = lp1, l2 = lp2;
        const float ha = hp_a;
        for (int i = 0; i < n; i++) {
            float f = frac(i), in = x[i];
            a += (in * in - a) * k1;
            b += (os::sqrt(a) - b) * k2;
            gg += (gt - gg) * kg;
            float amp = b * gg * (b * b / (b * b + 1.0e-6f));
            /* the octave: a band-limited square at half the note (its phase: half of the note's two cycles) */
            float dt = inc0 + dinc * f;
            p += dt;
            if (p >= 1.0f) { p -= 1.0f; od = 1.0f - od; }
            float ps = 0.5f * (p + od), ps2 = ps + 0.5f; if (ps2 >= 1.0f) ps2 -= 1.0f;
            float v = ((ps < 0.5f ? 1.0f : -1.0f) + blep(ps, 0.5f * dt) - blep(ps2, 0.5f * dt)) * amp;
            h1 += ha * (v - h1); v -= h1; h2 += ha * (v - h2); v -= h2;
            float lc = la0 + (la - la0) * f;
            l1 += lc * (v - l1); l2 += lc * (l1 - l2);
            v = l2;
            /* the voicings */
            float wg = gw.at(f), wr = gr.at(f);
            float m = mid.tick(v);
            v += wg * (2.0f * os::sat(m * 2.5f) * 0.6f - v);
            float s = shelf.tick(v);
            v += wr * (s - v);
            y[i] = in * (D0 + dD * f) + v * mk.at(f) * (O0 + dO * f);
        }
        ph = p; odd = od; ms1 = a; ms2 = b; gate = gg; hp1 = h1; hp2 = h2; lp1 = l1; lp2 = l2;
    }
};
OS_EFFECT(OctaveDlx)
