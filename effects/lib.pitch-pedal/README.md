# Pitch Pedal

A whammy: an expression pedal bends the pitch between two settings, up to two octaves up or down, on single notes and
chords. With no expression pedal, the footswitch makes the bend, or leave it still for harmonies and octaves.

| Knob | What it does |
|---|---|
| Heel | The shift with the pedal back, -24 to +24 semitones. 0 is your guitar as it is. |
| Toe | The shift with the pedal down, -24 to +24 semitones. +12 is an octave up. |
| Pedal | Where the pedal is: 0 % heel, 100 % toe, in between part of the way. Assign your expression pedal to it. |
| Glide | How long the bend takes, 10 ms to 2 s, when Pedal jumps or when you switch the block on. |
| Mix | The shifted sound against the dry one: 100 % shifted only, 50 % both (harmony). |

**With an expression pedal:** assign it to Pedal (on the pedal's screen or in the Manager's MIDI and expression
settings). **With a footswitch:** leave Pedal at 100 %, turn up Glide, and give a footswitch the block's On / Off: each time
it goes on, the pitch glides from Heel to Toe. **Fixed:** leave Pedal at 100 % and Glide at its shortest; Toe is
the interval.

OD/FX block, mono. Shifting up, it runs about 14 ms behind the guitar; shifting down, picked notes come out at once.
Modeled on the DigiTech Whammy's pedal; for its fixed list of intervals, see Whammo. About 6,800 instructions a block
(about 2.5 % of the DSP; 3 % at two octaves).
