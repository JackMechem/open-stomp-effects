# Ice Echo

A delay whose repeats are cut into short slices and played back an octave up, or at another interval: glassy,
sparkling, harp-like echoes. With more Repeats every round climbs another step, stacking into a shimmering cascade.

| Knob | What it does |
|---|---|
| Time | 60 to 1,500 ms: the time between repeats. |
| Repeats | 0 to 95 %: how much of each repeat comes back, shifted again. More is a longer, higher cascade. |
| Mix | How loud the repeats are. The dry signal stays at full level. |
| Interval | How far each repeat is shifted: -Octave, -5th, -4th, +3rd, +4th, +5th, +Octave or +Oct+5th. |
| Slice | 20 to 250 ms: the length of each slice. Short is a fast, glittering stutter; long, smoother phrases. |
| Blend | The sliced, shifted repeats against plain ones. 0: a plain delay. |
| Sync | Own (Time), or the tempo (tap or MIDI clock) times a note: 1/4, Dotted 1/8, 1/8, 1/8 Triplet or 1/16. |

Delay block, stereo: the slices take turns leaning left and right, so the sparkle jumps from side to side, and the
plain repeats play on both; the repeats are fed the mix of both sides, and a stereo input's sides pass through apart.
With the output on Mono every slice plays in the middle. Each slice is read by one head with a gap before the next, so
even an octave stays steady in pitch. Modeled on the Strymon TimeLine's Ice mode. About 5,800 instructions a block
(7,700 as a stereo block), about 2 % of the DSP.
