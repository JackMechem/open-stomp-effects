# EB Comp

A bass compressor that can squeeze the lows and highs apart, so a big low note doesn't swallow the attack and the
bottom stays even and solid. Normal is a plain, clean compressor; Tube is softer and adds valve warmth.

| Knob | What it does |
|---|---|
| Comp | How much it compresses: the threshold falls and the ratio rises together (1.5:1 to 6:1). The level stays about the same as it turns. |
| Gain | The output, -15 to +15 dB. At noon about as loud as the block switched off, whatever Comp and Mode are. |
| Mode | Multiband: the lows and highs (split at 220 Hz) compressed apart. Normal: one band. Tube: one band, slower and softer, with valve saturation that grows with Comp. |

OD/FX block, mono. Modeled on the EBS MultiComp. About 10,100 instructions a block, about 3.7 % of the DSP.
