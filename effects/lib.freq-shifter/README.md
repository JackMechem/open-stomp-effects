# Freq Shifter

Moves every frequency of your guitar by the same number of hertz. A few hertz mixed with the dry sound makes an
endless phaser that only ever climbs; tens of hertz a woozy detune; hundreds turn chords into clanging bells.

| Knob | What it does |
|---|---|
| Shift | 0.1 to 2,000 Hz: how far every frequency moves. |
| Direction | Up or Down (the left side; the right side moves the other way). |
| Mix | The shifted sound against the dry one. 50 % gives the deepest sweep; 100 % only the shifted sound. |
| Feedback | 0 to 90 %: feeds the shifted sound back in, so the sweep climbs again and again (the barber-pole sound). |
| Sweep | Moves Shift up and down, by up to 3 octaves each way. |
| Sweep Rate | How fast Sweep moves, 0.05 to 10 Hz. |

Mod block, stereo: the left side is shifted in the Direction chosen and the right side the other way, so the sweep
climbs on one side while it falls on the other. The two sides of a stereo input stay apart. With the output on Mono
it plays the left side. Modeled on the Bode Frequency Shifter. About 5,400 instructions a block (9,600 as a stereo
block), about 2 % of the DSP.
