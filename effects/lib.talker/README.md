# Talker

A vowel filter driven by your picking: each note opens from one vowel to another, "oo-ah" or "you-ee", and closes
again as it dies away, so the guitar seems to talk. Sensitivity sets how far a pick moves it.

| Knob | What it does |
|---|---|
| Voice | The two vowels it moves between: Oo-Ah, Oo-Ee, Oh-Ee, Ee-Ah, Ah-Ee, Oo-Eh, Uh-Ae or Ah-Oo. |
| Sensitivity | -100 to 100 %: how far your picking moves the vowel. At 0 it stays on the first vowel; below 0 the sweep runs the other way (it rests on the second vowel). |
| Attack | 1 to 200 ms: how fast a pick moves the vowel. |
| Decay | 30 to 2,000 ms: how fast it returns as the note dies away. |
| Blend | The vowel filter against the dry guitar. |
| Level | The output, -12 to +12 dB. At 0 dB it is about as loud as the block switched off. |

OD/FX block, mono. Each vowel is three resonances (formants) at a voice's frequencies, which glide from one vowel's
to the other's with the guitar's level. Modeled on the Electro-Harmonix Talking Machine. About 5,100 instructions a
block (about 2 % of the DSP).
