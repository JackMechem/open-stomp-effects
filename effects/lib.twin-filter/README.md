# Twin Filter

Two envelope filters at once: each note sweeps one resonant peak up and another down, so they cross like a
voice's formants and the bass says "yow". Blend keeps the dry bass, and its low end, underneath.

| Knob | What it does |
|---|---|
| Threshold | -50 to -10 dBFS: how hard you must play to move the filters. Lower is more sensitive. |
| Pitch | Moves both filters' ranges together, an octave down to an octave up. |
| Decay | 30 to 1,500 ms: how fast the filters return as the note dies away. |
| Blend | The filters against the dry bass. At 50 % both are full; below it the filters fade out, above it the dry bass. |
| Level | The output, -12 to +12 dB. At 0 dB about as loud as the block switched off with a bass, at any Blend; a guitar plays louder. |

OD/FX block, mono. The low filter rises from 250 to 900 Hz while the high one falls from 2.4 kHz to 1 kHz. Modeled
on the Aguilar Filter Twin. About 7,400 instructions a block, about 2.7 % of the DSP.
