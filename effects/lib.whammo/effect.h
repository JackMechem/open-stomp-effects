/* Whammo: a pitch shifter with its treadle parked: the guitar moved by a fixed interval, up to two octaves either
 * way, alone or mixed with the dry sound. Here:
 *
 *   the line   the guitar goes into a 4,096-sample line (85 ms). For a shift up it is low-passed first (four poles,
 *              Butterworth, at 18 kHz divided by the ratio), so that little folds back down when it is read faster
 *   the head   a read head moves through the line at the pitch ratio (2 for an octave up, 0.5 for an octave down),
 *              read with cubic interpolation. Reading faster than the line fills, it gains on the newest sample;
 *              slower, it falls behind. Before it gets too close (or too far), it must jump back (or forward)
 *   splices    the jump is made by a whole number of the note's cycles, so the sound carries on seamlessly: five
 *              blocks before it is due, the effect compares the last 512 samples before the head's splice point
 *              with the same stretch at every candidate jump, over a span longer than the lowest guitar note's
 *              cycle, and takes the jump where they match best (normalised correlation). First coarsely, in steps
 *              of 8 on a copy of the guitar low-passed at 2 kHz and kept every 8th sample (four blocks), then
 *              sample by sample around the best on the last 64 samples (one block), so no block pays for it all.
 *              The old head and the new one then crossfade over up to 4 ms. This keeps octaves steady, where two
 *              heads crossfading blindly make the pitch waver; chords, which have no one cycle, smear a little,
 *              as on the original
 *   Interval   -2 Oct, -1 Oct, -5th, -4th, -2nd, +2nd, +4th, +5th, +1 Oct, +2 Oct, and two detunes (Det Shallow:
 *              10 cents down, Det Deep: 25 cents down, mixed with the dry sound for a doubled, chorus-like sound)
 *   Treadle    where the treadle is parked: 0 % no shift, 100 % the full Interval, in between part of it (the
 *              shift in semitones scales with it). It glides, so turning it bends the pitch like the pedal
 *   Mix        the shifted sound against the dry one, at equal power: 100 % is the shifted sound alone, 50 %
 *              both (harmony). In the detune modes 100 % stops at an even blend
 *
 * The shifted sound runs 4 to 35 ms behind the guitar (the jumps' size: a few of the note's cycles), as a pitch
 * shifter's must. */
#pragma once
#include "os/osfx.h"

struct Whammo : os::Effect<Whammo> {
    static constexpr os::Info info = os::Info{"Whammo", os::Kind::Drive}.id("lib.whammo").author("Open Stomp");
    static constexpr const char *INTERVALS[12] = {"-2 Oct", "-1 Oct", "-5th", "-4th", "-2nd", "+2nd", "+4th", "+5th",
                                                  "+1 Oct", "+2 Oct", "Det Shallow", "Det Deep"};
    static constexpr float SEMIS[12] = {-24.0f, -12.0f, -7.0f, -5.0f, -2.0f, 2.0f, 5.0f, 7.0f, 12.0f, 24.0f,
                                        -0.1f, -0.25f};
    os::Knob interval{"Interval", INTERVALS, 12, 8};
    os::Knob treadle{"Treadle", 0.0f, 1.0f, 1.0f, os::Unit::Percent};
    os::Knob mix{"Mix", 0.0f, 1.0f, 1.0f, os::Unit::Percent};

    static constexpr uint32_t LEN = 4096;                      /* the line */
    static constexpr int DEC = 8, DLEN = LEN / DEC;            /* the analysis line: every 8th sample */
    static constexpr int PTS = 64;                             /* the coarse match: 64 of those (512 samples) */
    static constexpr int FINE_PTS = 64;                        /* the fine one: the last 64 samples, all of them */
    static constexpr int SPAN = 720;                           /* candidate jumps: longer than 73 Hz's cycle */
    static constexpr int LEAD = 160;                           /* the search starts this long before a splice */

    os::Ring line;
    float *dec = nullptr;                                      /* the analysis line, written twice (k, k + DLEN) so
                                                                  any 64 in a row can be read without wrapping */
    os::Biquad aa, aa2, dec_lp;                                /* anti-alias low-passes: for shifts up (four poles),
                                                                  and for the analysis line (2 kHz) */
    os::DcBlock dc;
    float aa_hz = 0.0f;
    os::Smooth dry, wet;
    uint32_t t = 0;                                            /* samples written */
    float r = 1.0f;                                            /* the ratio */
    float d = 300.0f, d_old = 0.0f;                            /* the heads' delays (samples) */
    int fade = 0, fade_len = 256;                              /* the crossfade: where in it (0: none) */
    float inv_fade = 1.0f / 256.0f;
    float d_splice = 300.0f;                                   /* where the head jumps */
    int l_min = 256;                                           /* the shortest jump */

    /* the search, across blocks */
    enum { IDLE, COARSE, FINE, READY } state = IDLE;
    bool up = true;                                            /* (the direction the search was made for) */
    uint32_t p_ref = 0;                                        /* where the match is made: the predicted splice point
                                                                  (in samples written), or the newest sample if that
                                                                  is still to come */
    const float *ref = nullptr;                                /* the coarse reference: the 64 analysis samples
                                                                  before the splice point */
    int cand = 0, cand_end = 0, best = 0;
    float best_score = -1.0f, e_cand = 0.0f, fine_ref[FINE_PTS] = {};

    void init(os::Host &h)
    {
        line.init(h, LEN);
        dec = h.alloc(2 * DLEN);
        dec_lp.lowpass(2000.0f, 0.7071f, fs());
    }
    void reset()
    {
        line.clear(); line.w = 0;
        for (int i = 0; i < 2 * DLEN; i++) dec[i] = 0.0f;
        aa.reset(); aa2.reset(); dec_lp.reset(); dc.reset(); dry.reset(); wet.reset();
        t = 0; d = d_splice; fade = 0; state = IDLE;
    }
    void knobs_changed()
    {
        int k = interval.index();
        float m = mix;
        if (k >= 10) m *= 0.5f;                                /* detunes: up to an even blend */
        dry.to(os::cos(0.5f * os::pi * m));
        wet.to(os::sin(0.5f * os::pi * m));
    }

    /* the line's sample at absolute position p (in samples written: p < t) */
    float at(uint32_t p) const { return line.b[p & line.mask]; }
    /* the 64 analysis samples before absolute position p (p rounded down to a multiple of 8) */
    const float *dec_before(uint32_t p) const { return dec + (((p >> 3) - PTS) & (DLEN - 1)); }

    void block()
    {
        dry.glide(glide_k()); wet.glide(glide_k());
        r = os::exp2(SEMIS[interval.index()] * treadle * (1.0f / 12.0f));
        float hz = r > 1.0f ? 18000.0f / r : 18000.0f;
        if (os::abs(hz - aa_hz) > 50.0f) { aa.lowpass(hz, 0.5412f, fs()); aa2.lowpass(hz, 1.3066f, fs()); aa_hz = hz; }
        /* the geometry for this ratio: the crossfade, the shortest jump (splices at least LEAD + fade apart), and
           where the head jumps (far enough from the newest sample for the fade and the search's lead) */
        float dr = r > 1.0f ? r - 1.0f : 1.0f - r;
        fade_len = dr * 192.0f > 192.0f ? (int)(192.0f / dr) : 192;
        if (fade_len < 48) fade_len = 48;
        inv_fade = 1.0f / (float)fade_len;
        l_min = (int)(dr * (float)(LEAD + fade_len + 48)) + 64;
        if (l_min < 256) l_min = 256;
        if (r >= 1.0f) d_splice = 8.0f + dr * (float)fade_len;
        else d_splice = (float)(l_min + SPAN + LEAD + 16);
        if (r != 1.0f) search();
    }

    /* ---- the search for the next jump ----
     * coarse: jumps in steps of 8, the analysis line's 64 samples before the new head's splice point against the
     * 64 before the old head's (4 blocks); fine: steps of 1 around the best, on the line's last 64 samples before
     * the splice point (1 block). Score: the correlation, squared over the candidate's energy (the reference's is
     * the same for all), positive correlations only. */
    void search()
    {
        bool now_up = r > 1.0f;
        if (state != IDLE && now_up != up) state = IDLE;       /* (the direction changed: start again) */
        if (state == IDLE) {
            if (fade) return;
            float rate = now_up ? r - 1.0f : 1.0f - r;         /* how fast the head nears its splice */
            float T = (now_up ? d - d_splice : d_splice - d) / rate;
            if (T > (float)LEAD) return;
            up = now_up;
            if (T < 0.0f) T = 0.0f;
            /* where the old head will be (to the 8), or the newest sample: the jump is a whole number of the note's
               cycles, so it can be found a little before the splice point (a shift down always has it) */
            int ahead = (int)T - (int)d_splice;
            p_ref = (t + (uint32_t)(ahead < 0 ? ahead : 0)) & ~7u;
            best = (l_min + SPAN / 2) & ~7;
            best_score = -1.0f;
            ref = dec_before(p_ref);
            float e = 0.0f;
            for (int j = 0; j < PTS; j++) e += ref[j] * ref[j];
            if (e < 1.0e-7f) { state = READY; return; }        /* (silence: any jump will do) */
            cand = (l_min + 7) & ~7;
            cand_end = cand + SPAN;
            e_cand = 0.0f;
            const float *c = dec_before(cand_at(cand));
            for (int j = 0; j < PTS; j++) e_cand += c[j] * c[j];
            state = COARSE;
        }
        if (state == COARSE) {
            for (int k = 0; k < SPAN / DEC / 4 + 1 && cand <= cand_end; k++, cand += DEC) {
                const float *c = dec_before(cand_at(cand));
                float x = dot64(ref, c);
                consider(cand, x, e_cand);
                /* the next candidate's 64: one older (up) or newer (down) */
                const float *n2 = dec_before(cand_at(cand + DEC));
                float in = up ? n2[0] : n2[PTS - 1], out = up ? c[PTS - 1] : c[0];
                e_cand += in * in - out * out;
                if (e_cand < 1.0e-12f) e_cand = 1.0e-12f;
            }
            if (cand > cand_end) {
                state = FINE;
                for (int j = 0; j < FINE_PTS; j++) fine_ref[j] = at(p_ref - FINE_PTS + j);
                cand = best - (DEC - 1);
                if (cand < l_min) cand = l_min;
                cand_end = best + (DEC - 1);
                best_score = -1.0f;
            }
            return;
        }
        if (state == FINE) {
            /* the stretch every candidate reads from, copied out once (oldest first): 64 + 14 samples */
            float span[FINE_PTS + 2 * DEC];
            int len = FINE_PTS + (cand_end - cand);
            uint32_t s0 = (up ? cand_at(cand_end) : cand_at(cand)) - FINE_PTS;
            float sq[FINE_PTS + 2 * DEC + 1];                  /* (running sums of squares: each one's energy) */
            sq[0] = 0.0f;
            for (int j = 0; j < len; j++) { float v = at(s0 + j); span[j] = v; sq[j + 1] = sq[j] + v * v; }
            for (; cand <= cand_end; cand++) {
                int o = (int)(cand_at(cand) - FINE_PTS - s0);
                float e = sq[o + FINE_PTS] - sq[o];
                consider(cand, dot64(fine_ref, span + o), (e > 0.0f ? e : 0.0f) + 1.0e-12f);
            }
            if (cand > cand_end) state = READY;
        }
    }
    static float dot64(const float *a, const float *b)        /* (four sums: the loads and multiplies overlap) */
    {
        float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
        for (int j = 0; j < 64; j += 4) {
            s0 += a[j] * b[j]; s1 += a[j + 1] * b[j + 1]; s2 += a[j + 2] * b[j + 2]; s3 += a[j + 3] * b[j + 3];
        }
        return (s0 + s1) + (s2 + s3);
    }
    /* where the new head would be at the splice, for a jump of l */
    uint32_t cand_at(int l) const { return up ? p_ref - (uint32_t)l : p_ref + (uint32_t)l; }
    void consider(int l, float x, float e)
    {
        float sc = x > 0.0f ? x * x / e : -1.0f;
        if (sc > best_score) { best_score = sc; best = l; }
    }

    /* ---- the shifter ---- */
    void splice(float jump)
    {
        d_old = d;
        d += jump;
        fade = fade_len;
        state = IDLE;
    }
    void run(const float *x, float *y, int n)
    {
        const float step = 1.0f - r;
        for (int i = 0; i < n; i++) {
            float v = x[i];
            line.push(aa2.tick(aa.tick(v)));
            float a = dec_lp.tick(v);
            if ((t & 7u) == 0) { uint32_t k = (t >> 3) & (DLEN - 1); dec[k] = a; dec[k + DLEN] = a; }
            t++;
            d += step;
            if (fade) d_old += step;
            /* due to jump: at the splice point (by the best jump found, or a middling one) */
            if (!fade && r != 1.0f) {
                float jump = (float)(state == IDLE ? l_min + SPAN / 2 : best);
                if (r > 1.0f && d <= d_splice) splice(jump);
                else if (r < 1.0f && d >= d_splice) splice(-jump);
            }
            if (d < 4.0f) d = 4.0f;
            if (d > (float)(LEN - 8)) d = (float)(LEN - 8);
            float s = line.cubic(d);
            if (fade) {
                float g = (float)fade * inv_fade;              /* the old head's share, 1 -> 0 */
                float o = d_old < 4.0f ? 4.0f : d_old > (float)(LEN - 8) ? (float)(LEN - 8) : d_old;
                s = s + (line.cubic(o) - s) * g;
                fade--;
            }
            float f = frac(i);
            y[i] = v * dry.at(f) + dc.tick(s) * wet.at(f);
        }
    }
};
OS_EFFECT(Whammo)
