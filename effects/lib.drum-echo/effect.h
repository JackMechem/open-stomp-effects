/* Drum Echo: a magnetic drum echo, after the Italian valve echo of the late fifties. Instead of tape, a spinning
 * drum with a magnetic rim passes a record head and four playback heads, evenly spaced: Time is the spacing (head 1),
 * heads 2, 3 and 4 come at two, three and four times it. Heads picks which ones are heard, from one head alone to all
 * four. Swell sends the heads that are heard back to the record head: with several heads the repeats multiply and
 * pile up into the dense, blooming wash the drum echo is known for (the more heads, the sooner it swells up into
 * oscillation).
 *
 * What goes onto the drum (and so every repeat, again on every pass): a low cut (100 Hz), Bass and Treble (shelves
 * at 120 Hz and 2.5 kHz, +-10 dB), the valve record amplifier (a soft saturation, biased so it is a little
 * asymmetric: even harmonics, then a DC block) and the heads' loss of highs (two poles at 4.5 kHz). The drum's speed
 * is steadier than tape's: only a slight wobble once per turn of the drum (it is not quite round; a turn is five
 * head spacings), which bends the far heads more, and no flutter. A new Time glides in a quarter of a second.
 * Sync: Own, or the tempo (tap / MIDI clock) times a note value, which sets the head spacing.
 *
 * Stereo: the heads heard are spread from left to right in order (one head: the middle). A mono block, and the
 * feedback, hear them all in the middle. The repeats are fed the mix of the two sides. */
#pragma once
#include "os/osfx.h"

struct DrumEcho : os::Effect<DrumEcho> {
    static constexpr os::Info info = os::Info{"Drum Echo", os::Kind::Delay}.id("lib.drum-echo").author("Open Stomp")
                                         .ring_out().stereo();
    static constexpr int NSEL = 12;
    static constexpr const char *SELECT[NSEL] = {"1", "2", "3", "4", "1+2", "2+3", "3+4", "1+3", "2+4", "1+2+3",
                                                 "2+3+4", "1+2+3+4"};
    static constexpr uint8_t HEADS[NSEL] = {1, 2, 4, 8, 3, 6, 12, 5, 10, 7, 14, 15};   /* bit 0: head 1 */
    static constexpr const char *SYNCS[6] = {"Own", "1/4", "Dotted 1/8", "1/8", "1/8 Triplet", "1/16"};

    os::Knob time{"Time", 30.0f, 400.0f, 80.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    os::Knob swell{"Swell", 0.0f, 1.0f, 0.5f, os::Unit::Percent};
    os::Knob volume{"Echo Volume", 0.0f, 1.0f, 0.55f, os::Unit::Percent};
    os::Knob heads{"Heads", SELECT, NSEL, 11};
    os::Knob bass{"Bass", -10.0f, 10.0f, 0.0f, os::Unit::dB};
    os::Knob treble{"Treble", -10.0f, 10.0f, 0.0f, os::Unit::dB};
    os::Knob sync{"Sync", SYNCS, 6, 0};

    static constexpr float MAX_MS = 640.0f;                     /* head 1 at most (head 4: 2.56 s) */
    os::Ring drum;
    os::HighPass1 low_cut;
    os::Biquad bass_eq, treble_eq;
    os::LowPass1 loss1, loss2;
    os::DcBlock dc;
    os::Lfo turn;
    float d = -1.0f, target = 0.0f, glide = 0.0f;              /* head 1's delay in samples, gliding */
    float tg[12] = {};                                          /* each head's gain: loop / mono, left, right */
    float g0[12] = {}, g1[12] = {}, g[12] = {};                 /* (the last block's, this block's, this sample's) */
    float h[4] = {};                                            /* what the heads play now */
    bool first = true;

    void init(os::Host &host)
    {
        drum.init(host, 1u << 17);                              /* 2.73 s */
        low_cut.set(100.0f, fs());
        loss1.set(4500.0f, fs());
        loss2.set(4500.0f, fs());
        glide = 1.0f / (0.25f * fs());
    }
    void knobs_changed()
    {
        bass_eq.low_shelf(120.0f, bass, fs());
        treble_eq.high_shelf(2500.0f, treble, fs());
        int s = heads.index(), bits = HEADS[s < 0 ? 0 : s >= NSEL ? NSEL - 1 : s], n = 0;
        for (int k = 0; k < 4; k++) n += bits >> k & 1;
        float norm = 1.0f / (0.5f + 0.5f * (float)n);            /* more heads: louder, but not n times */
        for (int k = 0, j = 0; k < 4; k++) {
            tg[k] = tg[4 + k] = tg[8 + k] = 0.0f;
            if (!(bits >> k & 1)) continue;
            float pan = n == 1 ? 0.0f : (float)(2 * j - (n - 1)) / (float)(n - 1);   /* -1 .. 1 in order */
            tg[k] = norm;
            tg[4 + k] = norm * (pan > 0.0f ? 1.0f - 0.6f * pan : 1.0f);
            tg[8 + k] = norm * (pan < 0.0f ? 1.0f + 0.6f * pan : 1.0f);
            j++;
        }
    }
    float synced(float own) const
    {
        static constexpr os::Note NOTE[5] = {os::Note::Quarter, os::Note::DottedEighth, os::Note::Eighth,
                                             os::Note::EighthTriplet, os::Note::Sixteenth};
        int s = sync.index();
        return s <= 0 ? own : os::note_ms(bpm(), NOTE[s > 5 ? 4 : s - 1]);
    }
    void block()
    {
        float ms = synced(time);
        target = (ms < MAX_MS ? ms : MAX_MS) * 0.001f * fs();
        if (d < 0.0f) d = target;
        turn.block(fs() / (5.0f * d), n(), fs());               /* once per turn of the drum */
        for (int k = 0; k < 12; k++) {                          /* a new Heads choice fades over, no click */
            g0[k] = first ? tg[k] : g1[k];
            g1[k] = first ? tg[k] : g1[k] + (tg[k] - g1[k]) * glide_k();
        }
        first = false;
    }
    /* one sample onto the drum and off the four heads (h[]) */
    void tick(float in, float fb)
    {
        float f = frac();
        for (int k = 0; k < 4; k++) g[k] = g0[k] + (g1[k] - g0[k]) * f;
        d += (target - d) * glide;
        float d1 = d * (1.0f + 0.0012f * turn.next());         /* the drum's wobble: +-0.12 % */
        h[0] = drum.read(d1 + 1.0f);
        h[1] = drum.read(2.0f * d1 + 1.0f);
        h[2] = drum.read(3.0f * d1 + 1.0f);
        h[3] = drum.read(4.0f * d1 + 1.0f);
        float rec = in + fb * (g[0] * h[0] + g[1] * h[1] + g[2] * h[2] + g[3] * h[3]);
        rec = treble_eq.tick(bass_eq.tick(low_cut.tick(rec)));
        rec = dc.tick((os::sat(1.8f * rec + 0.25f) - 0.24489796f) * (1.0f / 1.8f));   /* the valve (sat(0.25) taken off) */
        drum.push(loss2.tick(loss1.tick(rec)));
    }
    float sample(float in)                                      /* a mono block: every head in the middle */
    {
        float fb = ramp(swell), v = ramp(volume);
        tick(in, fb);
        return v * (g[0] * h[0] + g[1] * h[1] + g[2] * h[2] + g[3] * h[3]);
    }
    void sample(float &l, float &r)
    {
        float fb = ramp(swell), v = ramp(volume);
        tick(0.5f * (l + r), fb);
        float f = frac();
        for (int k = 4; k < 12; k++) g[k] = g0[k] + (g1[k] - g0[k]) * f;
        l = v * (g[4] * h[0] + g[5] * h[1] + g[6] * h[2] + g[7] * h[3]);
        r = v * (g[8] * h[0] + g[9] * h[1] + g[10] * h[2] + g[11] * h[3]);
    }
};
OS_EFFECT(DrumEcho)
