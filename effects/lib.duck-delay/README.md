# Duck Delay

A clean delay whose repeats duck while you play and swell back up when you stop or play softer. Your notes stay clear
and the echoes fill the gaps between phrases. Ping-Pong bounces the repeats between left and right.

| Knob | What it does |
|---|---|
| Time | 20 to 2,000 ms: the time between repeats. |
| Feedback | 0 to 95 %: how much of each repeat comes back. More is more repeats. |
| Mix | How loud the repeats are when they are not ducked. The dry signal stays at full level. |
| Duck | 0 to 30 dB: how far the repeats go down while you play. |
| Threshold | -60 to -10 dBFS: how loud you must play for the repeats to duck. They duck fully 6 dB above it. |
| Release | 50 to 2,000 ms: how long the repeats take to come back up once you play under Threshold. |
| Ping-Pong | Off: the repeats on both sides. On: the first repeat on the left, the next on the right, and so on. |
| Sync | Own (Time), or the tempo (tap or MIDI clock) times a note: 1/4, Dotted 1/8, 1/8, 1/8 Triplet or 1/16. |

Delay block, stereo: the repeats are fed the mix of both sides (the ducking listens to it too), and a stereo input's
sides pass through apart. With Ping-Pong Off the repeats play on both sides alike; with the output on Mono every
repeat plays. Only what you hear is ducked: the repeats keep going underneath, so they are there when you stop.
Modeled on the TC Electronic 2290's dynamic delay. About 4,300 instructions a block (4,900 as a stereo block), about
2 % of the DSP.
