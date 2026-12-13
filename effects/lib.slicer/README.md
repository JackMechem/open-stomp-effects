# Slicer

Chops the sound into rhythms in time with the tap tempo: a held chord comes out as a strummed, gated or galloping
rhythm part. Ten one-bar patterns of 16th notes, from straight chops to clave and stutters.

| Knob | What it does |
|---|---|
| Pattern | 16ths, 8ths, Accents, Gallop, Reverse Gallop, Tresillo, Clave, Offbeat, Stutter, Broken. |
| Sync | Tempo: the pedal's tempo (tap or MIDI clock). Own: the Tempo knob. |
| Tempo | 40 to 240 beats per minute, with Sync on Own. |
| Depth | How far the sound is cut between the steps, 0 to 100 %. |
| Attack | How fast each step opens, 0.5 to 40 ms: a hard chop to a soft pulse. |
| Duty | How long each step stays open, 10 to 100 % of a 16th: short stabs to legato. |
| Stereo | Same: both sides alike. Shifted: the right side plays the pattern a 16th later, so the steps bounce between the sides. |

Mod block, stereo; a stereo input's two sides stay apart. The output is made up for the level the chopping takes away
(at most +6 dB). The pattern starts from its first step when switched on. With the output on Mono it plays the left
side. Modeled on the Boss SL-2 Slicer. About 2,600 instructions a block (3,200 as a stereo block), about 1 % of the
DSP.
