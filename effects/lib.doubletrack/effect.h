/* Doubletrack: two tape machines, after the Strymon Deco. The first (Saturation, Tone, Volume) is a tape recorder
 * pushed into soft saturation; the second plays the same tape a little later (Lag Time), its speed wavering
 * (Wobble), and is mixed with the first (Blend), in phase or turned over (Mode). Very short lags comb-filter the two
 * into a flanger that goes "through zero" (the lag deck passes the reference: at a lag of 0 in Invert the two
 * cancel); a little longer is a chorus, then the double-tracked "two players" sound, then slapback and echo.
 *
 *   Saturation  the record level: from clean to a thick, compressed tape sound (0 .. +18 dB into a soft
 *               rational tanh-like curve, unity for small signals)
 *   Tone        the tape's top end: a high shelf at 3 kHz, -12 .. +6 dB
 *   Volume      the output, -12 .. +12 dB
 *   Lag Time    the lag deck behind the reference: -0.3 ms (ahead: through-zero flanging) .. 0 .. 3 ms (flanging)
 *               .. 50 ms (chorus, doubling) .. 150 ms (slapback) .. 300 ms (echo); it glides like a tape slowing
 *   Wobble      the lag deck's speed wavering: a random drift (new targets every 0.15 .. 0.5 s) and a 0.8 Hz sine,
 *               up to 1 ms each way; at 0 the lag stands still (a fixed comb at short lags)
 *   Blend       the lag deck's level, from none to as loud as the reference
 *   Mode        Sum (the decks in phase) or Invert (the lag deck turned over: hollow and thin at short lags,
 *               notches where Sum has peaks)
 *
 * Both decks read the same tape, so at equal times they match to the sample. The tape is a line of 16-bit samples
 * (14,592 of them: 304 ms, in the Mod block's 32 KB); the reference deck reads it 1.5 ms back, the lag deck 1.5 ms
 * plus the lag. Stereo: the reference plays each side's own signal (a stereo input's sides stay apart), the lag
 * deck the two sides' mix from the tape; the right side's lag deck reads 7 % shorter plus 0.3 ms, wobbling the
 * other way, which spreads it (a mono block: the left alone). */
#pragma once
#include "os/osfx.h"

struct Doubletrack : os::Effect<Doubletrack> {
    static constexpr os::Info info = os::Info{"Doubletrack", os::Kind::Mod}.id("lib.doubletrack").author("Open Stomp")
                                         .warm(10).stereo();
    static constexpr const char *MODES[2] = {"Sum", "Invert"};
    os::Knob saturation{"Saturation", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob tone{"Tone", 0.0f, 1.0f, 0.5f};
    os::Knob volume{"Volume", -12.0f, 12.0f, 0.0f, os::Unit::dB};
    os::Knob lag{"Lag Time", 0.0f, 1.0f, 0.6f, os::Unit::Percent};
    os::Knob wobble{"Wobble", 0.0f, 1.0f, 0.3f, os::Unit::Percent};
    os::Knob blend{"Blend", 0.0f, 1.0f, 0.7f, os::Unit::Percent};
    os::Knob mode{"Mode", MODES, 2, 0};

    static constexpr int N = 14592, REF = 72, RN = 128;                 /* the tape; the reference's place; its line */
    static constexpr float LAG_MS[9] = {-0.3f, 0.0f, 0.8f, 3.0f, 10.0f, 25.0f, 60.0f, 140.0f, 300.0f};
    int16_t *tape = nullptr;
    int w = 0;                                                          /* where the tape is written */
    float ref[2][RN] = {};                                              /* each side's own signal, 1.5 ms back */
    int rw = 0;
    os::Biquad shelf[2];
    os::LowPass1 head[2];                                               /* (the record head's top: 12 kHz) */
    os::DcBlock dc[2];                                                  /* (saturating a lopsided wave makes some DC) */
    os::Noise rnd;
    float ph = 0.0f, drift_a = 0.0f, drift_b = 0.0f, drift_t = 0.0f, drift_len = 0.3f;
    float d0[2] = {}, d1[2] = {};                                       /* each lag deck's delay at the block's ends */
    float drive = 1.0f, makeup = 1.0f;
    os::Smooth out, lag_level, ref_level;

    void init(os::Host &h)
    {
        tape = reinterpret_cast<int16_t *>(h.alloc(N / 2));
        for (int i = 0; i < 2; i++) head[i].set(12000.0f, fs());
        rnd.s = 9001u;
        lags(d1);
        d0[0] = d1[0];
        d0[1] = d1[1];
    }
    void knobs_changed()
    {
        drive = 1.0f + 7.0f * saturation * saturation;                 /* 0 .. +18 dB */
        makeup = (1.0f + 0.35f * saturation) / drive;
        for (int i = 0; i < 2; i++) shelf[i].high_shelf(3000.0f, os::lin(tone, -12.0f, 6.0f), fs());
        float b = blend, s = mode.index() == 1 ? -1.0f : 1.0f, norm = 1.0f / (1.0f + 0.6f * b);
        out.to(os::db_to_gain(volume));
        lag_level.to(s * b * norm);
        ref_level.to(norm);
    }
    /* the lag decks' delays (samples) now: the reference's place + the lag + the wobble, the right one 7 % shorter
     * plus 0.3 ms, wobbling the other way */
    void lags(float *d)
    {
        float u = 0.5f - 0.5f * os::cos(os::pi * drift_t / drift_len);
        float wob = (0.6f * (drift_a + (drift_b - drift_a) * u) + 0.4f * os::sin(os::two_pi * ph)) * wobble;   /* +-1 ms */
        float ms = os::table(LAG_MS, lag), k = 0.001f * fs();
        d[0] = os::clamp((float)REF + (ms + wob) * k, 2.0f, (float)(N - 4));
        d[1] = os::clamp((float)REF + (0.93f * ms + 0.3f - wob) * k, 2.0f, (float)(N - 4));
    }
    void block()
    {
        float dt = (float)n() / fs();
        ph += 0.8f * dt;
        if (ph >= 1.0f) ph -= 1.0f;
        drift_t += dt;
        if (drift_t >= drift_len) {                                     /* the next random target */
            drift_t -= drift_len;
            drift_a = drift_b;
            drift_b = rnd.next();
            drift_len = 0.325f + 0.175f * rnd.next();                   /* 0.15 .. 0.5 s */
        }
        d0[0] = d1[0];
        d0[1] = d1[1];
        lags(d1);
        float k = glide_k();
        out.glide(k);
        lag_level.glide(k);
        ref_level.glide(k);
    }
    float record(int i, float x)                                        /* (the saturation, before the tone) */
    {
        return dc[i].tick(os::sat(x * drive) * makeup);
    }
    float play(float d) const                                           /* the tape d samples back (linear) */
    {
        int i = (int)d;
        float f = d - (float)i;
        int a = w - i, b = a - 1;
        if (a < 0) a += N;
        if (b < 0) b += N;
        float ya = (float)tape[a], yb = (float)tape[b];
        return (ya + (yb - ya) * f) * (1.0f / 16383.0f);
    }
    void write(float v)
    {
        float c = os::clamp(v, -2.0f, 1.99f) * 16383.0f;
        tape[w] = (int16_t)(c < 0.0f ? c - 0.5f : c + 0.5f);
        if (++w >= N) w = 0;
    }
    float sample(float x)
    {
        float f = frac(), g = out.at(f), gl = lag_level.at(f), gr = ref_level.at(f);
        float v = shelf[0].tick(record(0, head[0].tick(x)));
        ref[0][rw] = v;
        write(v);
        float r = ref[0][(rw - REF) & (RN - 1)];
        rw = (rw + 1) & (RN - 1);
        float y = play(d0[0] + (d1[0] - d0[0]) * f + 1.0f);
        return (r * gr + y * gl) * g;
    }
    void sample(float &l, float &r)
    {
        float f = frac(), g = out.at(f), gl = lag_level.at(f), gr = ref_level.at(f);
        float vl = shelf[0].tick(record(0, head[0].tick(l))), vr = shelf[1].tick(record(1, head[1].tick(r)));
        ref[0][rw] = vl;
        ref[1][rw] = vr;
        write(0.5f * (vl + vr));
        float al = ref[0][(rw - REF) & (RN - 1)], ar = ref[1][(rw - REF) & (RN - 1)];
        rw = (rw + 1) & (RN - 1);
        float yl = play(d0[0] + (d1[0] - d0[0]) * f + 1.0f), yr = play(d0[1] + (d1[1] - d0[1]) * f + 1.0f);
        l = (al * gr + yl * gl) * g;
        r = (ar * gr + yr * gl) * g;
    }
};
OS_EFFECT(Doubletrack)
