# EB Drive

A bass overdrive around a simulated preamp tube. In Std the lows bypass the drive, so the fundamental stays clean and
punchy under the grit; Flat drives the whole bass for a looser, fuzzier sound; Tubesim adds a second tube stage.

| Knob | What it does |
|---|---|
| Drive | The tube stage's gain, 0 dB (clean) to 60 dB. |
| Mode | Tubesim: Std with a second tube stage (more compression, a little less top). Std: the lows below 200 Hz stay clean. Flat: the whole bass is driven. |
| Volume | The level, -15 to +15 dB. At noon about as loud as the block switched off, in any mode and at any Drive. |
| Tone | The drive's top end, a low-pass from 1.5 to 12 kHz (noon 4.2 kHz). An addition: the original has no tone control. |

OD/FX block, mono. Modeled on the EBS MultiDrive. About 14,100 instructions a block (17,000 in Tubesim), about 5.2 % of the DSP.
