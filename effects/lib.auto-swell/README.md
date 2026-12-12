# Auto Swell

Fades every note in, as if played with the guitar's volume knob, for violin-like swells and pads. Each new pick starts
from silence and reaches full level over Attack.

| Knob | What it does |
|---|---|
| Sensitivity | How soft a pick still starts a swell (-20 to -60 dBFS). A new note must also be 6 dB louder than what is still ringing. |
| Attack | 50 to 3,000 ms: how long a swell takes to reach full level. |
| Level | The output level, -12 to +12 dB. |

OD/FX block, mono. The sound is heard 1.5 ms late, so that a pick is found before it is heard: the note before fades
out in that time, without a click. About 2,900 instructions a block (about 1 % of the DSP).
