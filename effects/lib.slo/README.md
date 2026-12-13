# Slo

A dark, slow, wobbling reverb for ambient washes, in three textures: Dark adds an octave below to the trail, Rise
swells the reverb in after each note, and Dream is longer and lusher, with a vibrato over the trail.

| Knob | What it does |
|---|---|
| Mode | Dark, Rise or Dream. |
| Decay | Short to long: 1 to 15 s (Dream: 2 to 30 s). |
| Filter | Darker to brighter: the reverb's low-pass, 500 Hz to 8 kHz. |
| Depth | How much the trail's pitch wobbles, from still to seasick. |
| X | Its job depends on Mode. Dark: the octave below's level. Rise: the swell time, 0.1 to 4 s. Dream: the vibrato's depth. |
| Mix | The reverb's level; the dry sound always passes. |
| Rate | The wobble's speed, 0.1 to 4 Hz. |
| Wave | The wobble's shape. Sine: even. Warp: the pitch jumps up and sinks back slowly, like a warped record. Sink: it dips and comes back slowly, like a vibrato arm. |

Reverb block, stereo: fed the mix of both sides, the right side another mix of the reverb's four lines; with the
output on Mono it plays the left side. The original's Sustain footswitch has no counterpart: modules have no
footswitch. Modeled on the Walrus Audio Slö. About 11,400 instructions a block (12,500 as a stereo block), about 4 %
of the DSP.
