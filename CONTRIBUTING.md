# Contributing to the Open Stomp effects library

Thanks for wanting to add an effect! Anyone can: an effect needs only a merged pull request here, with no firmware or
Manager release. Once it's merged it shows up in Open Stomp Manager on the **Modules** page's **Library** tab (on the
Beta channel right away, on Stable with the next release of this library).

## The short version

1. Read [Adding an Effect](README.md#adding-an-effect): fork, start from the SDK's template in
   `effects/<your-id>/effect.h`, try it on a recording, write its `README.md`.
2. Run the same checks CI runs: `python3 tools/build_index.py --firmware ../open-stomp-firmware --only <your-id>`.
3. Open a pull request. CI builds and checks it; the maintainer listens to it before merging.

The [Rules](README.md#rules) say what every effect must pass: the licence (GPL-3.0), the CI checks (it must load and
run safely, stay within 40,000 instructions per block and fit in 32,704 bytes), a sensible level at its default
settings, and no copies of the firmware's own effects.

## Writing effects

- The [effect SDK](https://open-stomp.dev/firmware/sdk) explains how an effect is written, its knobs, stereo, memory
  and speed, and the desktop tools (`osfx.py new`, `run`, `bench`, `compare`).
- [Effect modules](https://open-stomp.dev/firmware/effect-modules) explains how the pedal loads and runs them.
- Not sure where to start, or want feedback on an idea before writing it? Ask in the firmware's
  [Discussions](https://github.com/JackMechem/open-stomp-firmware/discussions).

## Changing an effect

Fixes and improvements to the effects here are welcome too. If the effect is already published, raise its
`.version()` in the same pull request and keep its id (presets find an effect by its id).

## Code of conduct

Everyone taking part follows the [Code of Conduct](CODE_OF_CONDUCT.md).
