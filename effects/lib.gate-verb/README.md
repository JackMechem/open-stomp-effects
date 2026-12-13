# Gate Verb

The 1980s gated and reverse reverb: a dense burst after each note that stops dead after Length instead of fading away.
Gate is the big gated-snare sound, Reverse swells up and cuts off, Swell rises and falls with no tail.

| Knob | What it does |
|---|---|
| Type | Gate: full at once, sagging a little, then cut. Reverse: rising from nothing, then cut. Swell: rising and falling smoothly. |
| Length | 100 to 600 ms: how long the burst lasts. |
| Diffusion | Low is grainy, with echoes you can pick out; high is a smooth wash. |
| Tone | Darker to brighter: a low-pass on the burst, 2 to 12 kHz. |
| Mix | The burst's level; the dry sound always passes. |

Reverb block, stereo: fed the mix of both sides; each side sums the same 24 taps with its own signs, so the two
differ. With the output on Mono it plays the left side. Modeled on the Strymon BigSky's Nonlinear reverb. About 9,900
instructions a block (12,900 as a stereo block), about 4 % of the DSP.
