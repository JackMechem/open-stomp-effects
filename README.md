# Open Stomp Effects

Effects for pedals running the [Open Stomp firmware](https://github.com/JackMechem/open-stomp-firmware) that don't
come with the firmware. Each one is a single C++ header written with the firmware's
[effect SDK](https://github.com/JackMechem/open-stomp-firmware/tree/main/firmware/sdk). CI builds them into module
files (`.osfx`) and publishes them with an index, and
[Open Stomp Manager](https://github.com/JackMechem/open-stomp-manager) lists them on its Modules page, under
Available, to install with one click.

A new effect needs only a merged pull request here: no firmware or Manager release.

## What's Here

```
effects/<id>/effect.h     the effect (one OS_EFFECT)
effects/<id>/README.md    its name as the title, a one-paragraph description (the Manager shows it), its knobs
FIRMWARE_REF              the open-stomp-firmware tag the effects are built with (its SDK and tools/osfx.py)
tools/build_index.py      builds and checks every effect, writes dist/<id>-<version>.osfx and dist/index.json
tools/test_signal.py      the guitar-like test recording the checks play through each effect
```

| Effect | Block | What it does |
|---|---|---|
| [Auto Swell](effects/lib.auto-swell/README.md) | OD/FX | Fades every note in, as if played with the volume knob |
| [Bit Crusher](effects/lib.bit-crusher/README.md) | OD/FX | Fewer bits and a lower sample rate: lo-fi grit |
| [Ring Modulator](effects/lib.ring-modulator/README.md) | Mod | The guitar multiplied by a sine wave: bells and clangs (stereo) |

## Adding an Effect

1. Fork this repository and clone it. You also need an open-stomp-firmware checkout for the SDK and
   `tools/osfx.py`, and its toolchain (`nix develop` in its `firmware/` folder; see the SDK's README).
2. Start from a template, in a folder named after the effect's id:

   ```sh
   mkdir effects/jane.fuzz-box
   python3 ../open-stomp-firmware/tools/osfx.py new "Fuzz Box" --kind drive --author Jane -o effects/jane.fuzz-box/effect.h
   ```

   The id starts with your name, and the folder's name is the id. Change the `#include` line to
   `#include "os/osfx.h"`. Kinds: `drive` (the OD/FX block), `mod`, `delay`, `reverb`.
3. Try it on a recording, and measure it:

   ```sh
   python3 tools/test_signal.py di.wav                    # or a recording of your own guitar, 48 kHz
   python3 ../open-stomp-firmware/tools/osfx.py run effects/jane.fuzz-box/effect.h di.wav out.wav gain=0.8
   python3 ../open-stomp-firmware/tools/osfx.py bench effects/jane.fuzz-box/effect.h
   ```

4. Write `effects/jane.fuzz-box/README.md`: the name as its title, one short paragraph saying what it does (at most
   300 characters: the Manager shows it), then its knobs.
5. Run the checks CI runs, then open a pull request:

   ```sh
   python3 tools/build_index.py --firmware ../open-stomp-firmware --only jane.fuzz-box
   ```

   Without `--firmware`, it clones open-stomp-firmware at `FIRMWARE_REF` into `.firmware/`. Without the toolchain
   on `PATH`, it runs itself in the firmware's nix shell.

To change an effect that is published, raise its `.version()` in the same pull request: the pedal and the Manager
tell versions apart by that number alone. Keep its id: presets find an effect by its id.

## Rules

- **Licence.** Everything here is GPL-3.0 (`LICENSE`), as the SDK is. By opening a pull request you agree to your
  effect being published under it. Write it yourself, or port code whose licence allows it, and say where it's from.
- **It must pass CI.** `tools/build_index.py` checks every effect:
  - it builds with the SDK at `FIRMWARE_REF`, and the module loads and runs in the emulator of the pedal's processor
    with only its own memory present (`osfx.py build`): no access outside its memory, no runaway loops, no NaN;
  - the test recording through it at its default settings (as a mono block, and stereo if it is stereo) has no NaN,
    peaks under +6 dBFS (the recording peaks at -6 dBFS) and isn't silent;
  - it costs at most **40,000 instructions per 32-sample block** (as a mono block, and as a stereo block for a
    stereo effect), as `osfx.py build` measures it. The firmware's own effects measure 2,400 (Chorus) to 34,400
    (Rodent, an op-amp drive oversampled 4x); Hall is 24,000. 40,000 lets in an effect as heavy as the heaviest of
    them, and keeps any one effect under about a sixth of the pedal's DSP (about 2,700 instructions per 1 %), which
    still leaves room for an amp model, a cab and the rest of a chain;
  - the module fits a place in the pedal's store (32,704 bytes);
  - its id is its folder's name, isn't taken, and doesn't start with `os.` or `sdk.` (the firmware's own); it has an
    author; its name isn't taken;
  - an effect whose `effect.h` changed since the published beta has a higher version.
- **Sound.** A maintainer listens to it before merging. Keep the output near the input's level at the default
  settings, and the default settings useful.
- **No copies of the firmware's own effects.** They come with the firmware already.

## Releases

CI publishes two indexes on GitHub Pages:

| Channel | Built from | Index |
|---|---|---|
| Beta | `main`, on every merge | https://jackmechem.github.io/open-stomp-effects/beta/index.json |
| Stable | the newest release tag | https://jackmechem.github.io/open-stomp-effects/stable/index.json |

The Manager reads the one for its update channel (Settings > About > Updates). A release is a tag named after the
day, `vYYYY.MM.DD` (`v2027.01.15`; a second one that day: `v2027.01.15.2`), on a commit of `main`:

```sh
git tag v2027.01.15 && git push origin v2027.01.15
```

Every deploy builds both channels again from their sources, so a stable index always matches its tag. Until the
first tag the stable index lists no effects.

The Manager ships with a copy of the stable index and its files, made when the Manager is built, for installing
without a network.

### The index

`index.json` (format 1): `format`, `channel`, `commit`, `date`, `firmware_ref`, and `effects`, each with `id`,
`name`, `kind` (`drive`, `mod`, `delay`, `reverb`), `version`, `author`, `description`, `knobs` (names), `stereo`,
`size` (bytes), `cost` and `cost_stereo` (instructions per 32-sample block; `cost_stereo` null for a mono effect),
`sha256` (of the module file), `source_sha256` (of `effect.h`), `format` and `abi` (the module file's),
`min_firmware` and `min_build` (the first firmware release that loads it), `file` and `url`. New fields may be added
without raising `format`.
