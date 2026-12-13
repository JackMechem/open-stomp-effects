# Multiplexer

A smooth, round sub-octave for bass, with its own low-pass to take it from sine-like to buzzy and a low-pass on
your dry bass, mixed on two levels. The sub swells in softly behind each note; it tracks one note at a time.

| Knob | What it does |
|---|---|
| Sub | The sub-octave, 0 to 100 %. At 80 % it is about as loud as the dry bass. |
| Bass | The sub's low-pass, 50 Hz to 1.2 kHz: low is smooth and sine-like, high lets the square's buzz through. |
| High | The dry bass's low-pass, 250 Hz (dark, thumpy) to 16 kHz (fully open). |
| Direct | Your dry bass, 0 to 100 %. At 80 %, with High fully up, it is as loud as the block switched off. |

OD/FX block, mono. The note is tracked (the lowest, strongest one, B0 to G4 and over) and the sub is a new square
wave at half its frequency, band-limited, through the Bass filter. It swells in 10 to 55 ms after each pick, once
the new note is sure. Modeled on the Electro-Harmonix Octave Multiplexer. About 8,000 instructions a block, about
3.0 % of the DSP.
