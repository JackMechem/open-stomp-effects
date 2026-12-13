# Auto Pan

Moves the sound from one side to the other and back: a smooth glide with the triangle wave, a hard jump between the
sides with the square, at its own rate or in time with the tap tempo.

| Knob | What it does |
|---|---|
| Rate | 0.1 to 10 Hz: full left-right-left cycles per second (Sync Own). |
| Depth | How far the sound travels, 0 to 100 %: at full, all the way to each side. |
| Wave | 0 % a triangle (a steady glide), 100 % nearly a square (the sound jumps and sits on each side). |
| Sync | Own: at Rate. Tempo: one cycle per Note at the pedal's tempo (tap or MIDI clock). |
| Note | The cycle's length with Sync on Tempo: 1/1 to 1/16, dotted and triplets too. |

Mod block, stereo: the two sides' levels follow a constant-power law, so the sound is as loud in the middle as at the
sides; a stereo input's left side is turned by the left level and its right by the right. With the output on Mono it
plays the left side, which pulses like a tremolo. Modeled on the Boss PN-2 Tremolo/Pan. About 1,700 instructions a
block (2,200 as a stereo block), under 1 % of the DSP.
