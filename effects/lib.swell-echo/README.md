# Swell Echo

Every note fades in from silence, as if played with the guitar's volume knob, and trails off into soft, gently
wavering repeats. Pads and violin-like swells without touching the guitar.

| Knob | What it does |
|---|---|
| Time | 20 to 2,000 ms: the time between repeats. |
| Repeats | 0 to 95 %: how much of each repeat comes back. More is more repeats. |
| Mix | How loud the repeats are. |
| Swell Time | 50 to 3,000 ms: how long a note takes to fade in to full level. |
| Mod | How much the repeats waver in pitch (a slow wobble of up to 3 ms). |
| Sensitivity | How soft a pick still starts a swell (-20 to -60 dBFS). A new note must also be 6 dB louder than what is still ringing. |
| Sync | Own (Time), or the tempo (tap or MIDI clock) times a note: 1/4, Dotted 1/8, 1/8, 1/8 Triplet or 1/16. |

Delay block, stereo: the right side's repeats waver the other way, which spreads them; each side's dry signal swells
on its own side. The repeats are fed the mix of both sides. With the output on Mono it plays the left side. The dry
signal swells too while it is on, and is heard 1.5 ms late, so that a pick is found before it is heard; switched off,
the dry signal is back and the repeats ring out. Modeled on the Line 6 DL4's Auto-Volume Echo. About 4,800
instructions a block (6,100 as a stereo block), about 2 % of the DSP.
