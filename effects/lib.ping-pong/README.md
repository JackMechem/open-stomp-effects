# Ping Pong

Two delays in one, the second a set ratio of the first: a quarter note against a dotted eighth, say. Bounce the
repeats from left to right, run both at once for two rhythms, or chain them so every echo echoes again.

| Knob | What it does |
|---|---|
| Time | 20 to 2,000 ms: delay 1. |
| Ratio | Delay 2 as a share of delay 1: 1/4, 1/3, 1/2, 2/3, 3/4, 1, 4/3, 3/2 or 2 (at most 2,000 ms). |
| Repeats | 0 to 95 %: how much comes back. More is more repeats. |
| Mix | How loud the repeats are. The dry signal stays at full level. |
| Mode | Series: delay 1 feeds delay 2, so every repeat comes back again. Parallel: both delays at once, each with its own repeats. Ping-Pong: the repeats bounce from delay 1 on the left to delay 2 on the right and back. |
| Filter | The repeats' high cut, 1 kHz (dark, each repeat darker) to 16 kHz (clean). |
| Sync | Own (Time), or the tempo (tap or MIDI clock) times a note: 1/4, Dotted 1/8, 1/8, 1/8 Triplet or 1/16 sets delay 1. |

Delay block, stereo: delay 1 plays on the left, delay 2 on the right (Series and Parallel: each with a little of the
other); the repeats are fed the mix of both sides, and a stereo input's sides pass through apart. With the output on
Mono both delays play. Modeled on the Strymon TimeLine's Dual mode. About 4,800 instructions a block (5,400 as a
stereo block), about 2 % of the DSP.
