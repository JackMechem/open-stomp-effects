# OC2

An analog-style octave divider: one and two octaves under the note you play, mixed with your guitar. The octaves
follow your picking, sound round and synth-like, and track single notes best; chords and high notes make it stumble.

| Knob | What it does |
|---|---|
| Direct Level | The dry guitar, 0 to 100 %. At 80 % it is as loud as the block switched off. |
| Oct 1 | The voice one octave down, 0 to 100 %. At 80 % it is about as loud as the dry guitar. |
| Oct 2 | The voice two octaves down, 0 to 100 %. |

OD/FX block, mono. The octaves are made the way the original makes them: the note's cycles are counted from a
low-passed copy of the guitar, and flip-flops switch that copy's polarity every cycle (one octave down) and every
other cycle (two octaves down). Modeled on the Boss OC-2 Octave. About 6,700 instructions a block (about 2.5 % of
the DSP).
