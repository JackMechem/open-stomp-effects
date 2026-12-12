# Bit Crusher

Rounds each sample to fewer bits and holds it at a lower sample rate: the grit of early digital gear, from a little
hair to broken video-game sounds.

| Knob | What it does |
|---|---|
| Bits | 2 to 16. Fewer bits: coarser steps, more noise and a choppy fade-out as notes die away. |
| Rate | 1,000 to 48,000 Hz: how often a new sample is taken. Lower rates fold the highs back down as odd, metallic tones. |
| Tone | Softens the top end of the crushed sound (1.5 to 20 kHz). |
| Mix | The crushed sound against the clean one. |

OD/FX block, mono. About 1,500 instructions a block (under 1 % of the DSP).
