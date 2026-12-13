# Micro Syn

An analog-style bass synth: a square an octave down, your bass, a buzzy octave up and a square at the note, mixed on
four levels and swept by a resonant filter on every note, from Start to Stop. It plays one note at a time.

| Knob | What it does |
|---|---|
| Sub Octave | A square wave an octave under the note, 0 to 100 %. |
| Bass | Your bass itself, 0 to 100 %. |
| Voice | A rounded, buzzy wave an octave over the note (a rectifier's shape), 0 to 100 %. |
| Square | A square wave at the note, 0 to 100 %. At 100 % each made voice is about as loud as your bass. |
| Start | Where the filter starts on each note: 60 Hz (0 %) to 6 kHz (100 %), evenly in pitch. |
| Stop | Where the sweep ends and stays until the next note, 60 Hz to 6 kHz. Above Start it sweeps up, below it sweeps down. |
| Rate | How fast it sweeps from Start to Stop: 3 s (0 %) to 15 ms (100 %). |
| Resonance | The peak at the cutoff, 0 to 100 % (Q 0.5 to 10): it whistles as it sweeps. The lows pass at any setting. |

OD/FX block, mono. The note is tracked (the lowest, strongest one, B0 to G4 and over) and the made voices play at
it, band-limited, following your playing's level; they come in 10 to 55 ms after each pick, once the new note is
sure, so no note starts on the old pitch. Modeled on the Electro-Harmonix Bass Micro Synth (its Attack Delay is left
out to keep to eight knobs). About 9,400 instructions a block, about 3.5 % of the DSP.
