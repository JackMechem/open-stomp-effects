# SYB5

A bass synth: your note played again by a saw, square or pulse wave through a resonant filter that opens with your
picking or sweeps on every note, mixed with your bass. The synth follows your dynamics and plays one note at a time.

| Knob | What it does |
|---|---|
| Variation | The wave and what the filter does. Saw, Square, Pulse: it opens with your picking. Saw Decay, Sqr Decay, Pulse Decay: each note opens it five octaves and it closes over Decay. Saw Rise: it opens over Decay. PWM: a pulse whose width swings, opening with your picking. Saw + Sub: a saw with a square an octave down, Decay sweep. |
| Frequency | Where the filter rests, 50 Hz to 3 kHz. |
| Resonance | The peak at the cutoff, 0 to 100 % (a four-pole low-pass, its peak Q 0.5 to 12). |
| Decay | 30 ms to 3 s: how long the filter takes to close (Saw Rise: to open), or to follow your picking down. |
| Effect Level | The synth, 0 to 100 %. At 70 % it is about as loud as your bass. |
| Direct Level | Your bass, 0 to 100 % (100 %: as it comes in). |

OD/FX block, mono. The note is tracked (the lowest, strongest one, B0 to G4 and over) and the synth plays it,
band-limited; it comes in 10 to 55 ms after each pick, once the new note is sure, so no note starts on the old
pitch. Its variations are its own, in the original's spirit. Modeled on the Boss SYB-5 Bass Synthesizer. About 8,600
instructions a block, about 3.2 % of the DSP.
