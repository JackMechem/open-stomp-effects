# Octave Dlx

A thick, analog-style octave down for bass, mixed with your dry bass, with two voicings for the octave: Growl adds
grit and mids so it cuts through, Girth adds low end. It tracks one note at a time.

| Knob | What it does |
|---|---|
| Dry | Your bass, 0 to 100 %. At 80 % it is as loud as the block switched off. |
| Oct | The octave down, 0 to 100 %. At 80 % it is about as loud as the dry bass, with any voicing. |
| Growl | Off or On: the octave brighter, with a mid boost at 700 Hz and some grit. |
| Girth | Off or On: +7 dB under 110 Hz on the octave, bigger and rounder. |

OD/FX block, mono. The note is tracked (the lowest, strongest one, B0 to G4 and over) and the octave is a new square
wave at half its frequency, band-limited and rounded off by a filter that follows the note. It comes in 10 to 55 ms
after each pick, once the new note is sure. Modeled on the MXR M288 Bass Octave Deluxe. About 9,000 instructions a
block, about 3.3 % of the DSP.
