# Multi Tap

Every note comes back as a little rhythm of echoes, spread across left and right: even sixteenths, triplets, a
gallop, a 3-3-2, a rising swell, a bouncing ball. With Repeats the whole pattern comes round again, softer each time.

| Knob | What it does |
|---|---|
| Time | 20 to 2,000 ms: the length of the whole pattern (its last echo lands on it). |
| Pattern | Even 4, Triplets, Gallop, Rev Gallop, 3-3-2, Swell (each echo louder), Bounce (ever closer and softer) or Shuffle. |
| Repeats | 0 to 95 %: how loud the pattern comes round again. 0: it plays once. |
| Mix | How loud the echoes are. The dry signal stays at full level. |
| Spread | How far the echoes are spread between left and right. 0: all in the middle. |
| Filter | The echoes' high cut, 1 kHz (dark, each round darker) to 16 kHz (clean). |
| Sync | Own (Time), or the tempo (tap or MIDI clock) times a note: 1/4, Dotted 1/8, 1/8, 1/8 Triplet or 1/16 sets the pattern's length. |

Delay block, stereo: each echo has its own place between left and right, widened by Spread; the line is fed the mix
of both sides, and a stereo input's sides pass through apart. With the output on Mono every echo plays in the middle.
A new Pattern fades in over 30 ms. Modeled on the Strymon TimeLine's Pattern mode. About 6,900 instructions a block
(7,300 as a stereo block), about 3 % of the DSP.
