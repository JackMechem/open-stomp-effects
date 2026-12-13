# Bloom

A reverb that swells up after you play instead of starting at once: each note is smeared and sent round a loop before
it reaches the reverb, so the reverb grows for a moment, then fades over Decay. Slow, rising pads under every chord.

| Knob | What it does |
|---|---|
| Decay | 1 to 20 s: how long the reverb takes to die away (-60 dB). |
| Length | 100 to 600 ms: the bloom loop's length. Longer takes longer to swell and smears more. |
| Feedback | How much of the bloom loop goes round again. More keeps the swell growing for longer. |
| Tone | Darker to brighter: the damping in both loops, 1.2 to 9.6 kHz. |
| Mix | The reverb's level; the dry sound always passes. |

Reverb block, stereo: fed the mix of both sides, the right side another mix of the reverb's four lines; with the
output on Mono it plays the left side. Modeled on the Strymon BigSky's Bloom reverb. About 10,500 instructions a block
(11,500 as a stereo block), about 4 % of the DSP.
