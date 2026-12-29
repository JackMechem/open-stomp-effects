# Prestige

A versatile clean boost inspired by the JHS Prestige, from subtle buffer-like presence enhancement to a strong level lift that pushes a downstream amp or drive into breakup. The effect models audible gain and EQ, not physical cable buffering or tube distortion.

## Knobs

|Knob|Range|What it does|
|-|-|-|
|**Volume**|`0–1`|Combines buffer/enhancement and boost. `0` is near-unity with subtly enhanced presence; `1` reaches approximately **+27 dB** of clean gain.|

**Default:** `volume=0.25`.

### Suggested settings

|Volume|Designed use|Approx. boost|
|-|-|-|
|`0.00`|Buffer/enhancer|0 dB|
|`0.25`|Slight lift|+3 dB|
|`0.50`|Dynamic solo boost|+10 dB|
|`0.75`|Push downstream amp/drive|+18 dB|
|`1.00`|Maximum boost|+27 dB|

OD/FX block, mono. Independent digital approximation of the JHS Prestige; floating-point processing with no heap or libm, and single-state input/presence filters. About 6,400 insturctions a block and about 1% of the DSP.