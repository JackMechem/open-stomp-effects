# Freeze

Holds a note for ever as a smooth drone to play over. Pick a note firmly and a moment later it is caught and sustained
at its own pitch; the next note you pick replaces it, the old drone fading out as the new one fades in.

| Knob | What it does |
|---|---|
| Sensitivity | How soft a pick still catches a new note (-20 to -60 dBFS). A new note must also be twice as loud as what is still ringing. |
| Hold | How long a drone lasts: it fades away in 1 to 60 s. At 100 % it lasts until the next note. |
| Speed | 20 to 3,000 ms: how fast a new drone fades in and the old one out. |
| Mix | The drone's level; at 100 % about as loud as the note it caught. The dry sound always passes. |

A drone starts about 0.3 s after its pick: the effect records a quarter of a second of the note, then finds the loop
length at which it repeats seamlessly. It is not a ring-out effect: switched off, the drone stops. Reverb block,
stereo: the right side plays the same loop from another point, so the sides differ but agree in pitch; a stereo
input's sides pass apart. With the output on Mono it plays the left side. Modeled on the EHX Freeze and the Superego's
auto mode. About 3,200 instructions a block (3,900 as a stereo block), about 1 % of the DSP. While it looks for a
loop, for about 50 blocks, it takes up to about 7,000 more.
