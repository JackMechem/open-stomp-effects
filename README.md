# Open Stomp Effects

Effects for pedals running the [Open Stomp firmware](https://github.com/JackMechem/open-stomp-firmware) that don't
come with the firmware. Each one is a single C++ header written with the firmware's
[effect SDK](https://github.com/JackMechem/open-stomp-firmware/tree/main/firmware/sdk). CI builds them into module
files (`.osfx`) and publishes them with an index, and
[Open Stomp Manager](https://github.com/JackMechem/open-stomp-manager) lists them on its Modules page, on the
Library tab, to install with one click.

A new effect needs only a merged pull request here: no firmware or Manager release.

## What's Here

```
effects/<id>/effect.h     the effect (one OS_EFFECT)
effects/<id>/README.md    its name as the title, a one-paragraph description (the Manager shows it), its knobs
FIRMWARE_REF              the open-stomp-firmware tag or commit the effects are built with (its SDK and tools/osfx.py)
tools/build_index.py      builds and checks every effect, writes dist/<id>-<version>.osfx and dist/index.json
tools/test_signal.py      the guitar-like test recording the checks play through each effect
```

| Effect | Block | Modeled on |
|---|---|---|
| [Aggro](effects/lib.aggro/README.md) (bass) | OD/FX | Aguilar Agro |
| [AO Bass](effects/lib.ao-bass/README.md) (bass) | OD/FX | Darkglass Alpha·Omega |
| [Auto Swell](effects/lib.auto-swell/README.md) | OD/FX | Open Stomp original: every note fades in, as if played with the volume knob |
| [B7 Bass](effects/lib.b7-bass/README.md) (bass) | OD/FX | Darkglass Microtubes B7K |
| [Bass Muff](effects/lib.bass-muff/README.md) (bass) | OD/FX | Electro-Harmonix Bass Big Muff Pi |
| [BD2](effects/lib.bd2/README.md) | OD/FX | Boss BD-2 Blues Driver |
| [Bender II](effects/lib.bender-ii/README.md) | OD/FX | Sola Sound Tone Bender MkII |
| [Bit Crusher](effects/lib.bit-crusher/README.md) | OD/FX | Open Stomp original: fewer bits and a lower sample rate, lo-fi grit |
| [Breaker](effects/lib.breaker/README.md) | OD/FX | Marshall Bluesbreaker pedal |
| [Cali Comp](effects/lib.cali-comp/README.md) | OD/FX | Origin Effects Cali76 |
| [Chainsaw](effects/lib.chainsaw/README.md) | OD/FX | Boss HM-2 Heavy Metal, Color Mix full up |
| [Cocked Wah](effects/lib.cocked-wah/README.md) | OD/FX | Dunlop Cry Baby |
| [Dist Plus](effects/lib.dist-plus/README.md) | OD/FX | MXR Distortion+ |
| [Drop Tune](effects/lib.drop-tune/README.md) | OD/FX | DigiTech Drop |
| [Duality](effects/lib.duality/README.md) (bass) | OD/FX | Darkglass Duality Fuzz |
| [EB Comp](effects/lib.eb-comp/README.md) (bass) | OD/FX | EBS MultiComp |
| [EB Drive](effects/lib.eb-drive/README.md) (bass) | OD/FX | EBS MultiDrive |
| [Fuzz Fact](effects/lib.fuzz-fact/README.md) | OD/FX | ZVEX Fuzz Factory |
| [GEB7](effects/lib.geb7/README.md) (bass) | OD/FX | Boss GEB-7 Bass Equalizer |
| [Hammer Pre](effects/lib.hammer-pre/README.md) (bass) | OD/FX | Aguilar Tone Hammer |
| [Harm Boost](effects/lib.harm-boost/README.md) (bass) | OD/FX | Darkglass Harmonic Booster |
| [Hyper Comp](effects/lib.hyper-comp/README.md) (bass) | OD/FX | Darkglass Hyper Luminal |
| [Klone](effects/lib.klone/README.md) | OD/FX | Klon Centaur |
| [LMB3](effects/lib.lmb3/README.md) (bass) | OD/FX | Boss LMB-3 Bass Limiter Enhancer |
| [M80 DI](effects/lib.m80-di/README.md) (bass) | OD/FX | MXR M80 Bass D.I.+ |
| [M87 Comp](effects/lib.m87-comp/README.md) (bass) | OD/FX | MXR M87 Bass Compressor |
| [Micro Syn](effects/lib.micro-syn/README.md) (bass) | OD/FX | Electro-Harmonix Bass Micro Synth |
| [MT2](effects/lib.mt2/README.md) | OD/FX | Boss MT-2 Metal Zone |
| [Muff](effects/lib.muff/README.md) | OD/FX | Electro-Harmonix Big Muff Pi |
| [Multiplexer](effects/lib.multiplexer/README.md) (bass) | OD/FX | Electro-Harmonix Octave Multiplexer |
| [Mutron](effects/lib.mutron/README.md) (bass) | OD/FX | Musitronics Mu-Tron III |
| [OC Drive](effects/lib.oc-drive/README.md) | OD/FX | Fulltone OCD |
| [OC2](effects/lib.oc2/README.md) | OD/FX | Boss OC-2 Octave |
| [Octave Dlx](effects/lib.octave-dlx/README.md) (bass) | OD/FX | MXR M288 Bass Octave Deluxe |
| [Octavio](effects/lib.octavio/README.md) | OD/FX | Roger Mayer Octavia |
| [ODB3](effects/lib.odb3/README.md) (bass) | OD/FX | Boss ODB-3 Bass OverDrive |
| [Pitch Pedal](effects/lib.pitch-pedal/README.md) | OD/FX | DigiTech Whammy (expression pedal or footswitch) |
| [Range Boost](effects/lib.range-boost/README.md) | OD/FX | Dallas Rangemaster |
| [Ratt2](effects/lib.ratt2/README.md) | OD/FX | Pro Co RAT 2 |
| [SA Bass](effects/lib.sa-bass/README.md) (bass) | OD/FX | Tech 21 SansAmp Bass Driver DI |
| [SA Pre](effects/lib.sa-pre/README.md) | OD/FX | Tech 21 SansAmp GT2 |
| [SVT Pre](effects/lib.svt-pre/README.md) (bass) | OD/FX | Ampeg SCR-DI |
| [SYB5](effects/lib.syb5/README.md) (bass) | OD/FX | Boss SYB-5 Bass Synthesizer |
| [Talker](effects/lib.talker/README.md) | OD/FX | Electro-Harmonix Talking Machine |
| [Tim Drive](effects/lib.tim-drive/README.md) | OD/FX | Paul Cochrane Timmy |
| [Twin Filter](effects/lib.twin-filter/README.md) (bass) | OD/FX | Aguilar Filter Twin |
| [VMT Bass](effects/lib.vmt-bass/README.md) (bass) | OD/FX | Darkglass Vintage Microtubes |
| [VT Bass](effects/lib.vt-bass/README.md) (bass) | OD/FX | Tech 21 SansAmp VT Bass |
| [Whammo](effects/lib.whammo/README.md) | OD/FX | DigiTech Whammy |
| [Woolly](effects/lib.woolly/README.md) (bass) | OD/FX | ZVEX Wooly Mammoth |
| [Auto Pan](effects/lib.auto-pan/README.md) | Mod, stereo | Boss PN-2 Tremolo/Pan |
| [CE1](effects/lib.ce1/README.md) | Mod, stereo | Boss CE-1 Chorus Ensemble |
| [CEB3](effects/lib.ceb3/README.md) (bass) | Mod, stereo | Boss CEB-3 Bass Chorus |
| [Dimension](effects/lib.dimension/README.md) | Mod, stereo | Boss DC-2 Dimension C |
| [Doubletrack](effects/lib.doubletrack/README.md) | Mod, stereo | Strymon Deco |
| [Dual Phase](effects/lib.dual-phase/README.md) | Mod, stereo | Mu-Tron Bi-Phase |
| [Freq Shifter](effects/lib.freq-shifter/README.md) | Mod, stereo | Bode Frequency Shifter |
| [Harmonic Trem](effects/lib.harmonic-trem/README.md) | Mod, stereo | The harmonic tremolo of Fender brownface amps |
| [Ladder Filter](effects/lib.ladder-filter/README.md) | Mod, stereo | Moog Moogerfooger MF-101 Lowpass Filter |
| [Mistress](effects/lib.mistress/README.md) | Mod, stereo | Electro-Harmonix Electric Mistress |
| [Mod Onety 1](effects/buckstab.mod11/README.md) | Mod, stereo | Electro-Harmonix Mod 11 |
| [Ring Modulator](effects/lib.ring-modulator/README.md) | Mod, stereo | Open Stomp original: the guitar multiplied by a sine wave, bells and clangs |
| [Slicer](effects/lib.slicer/README.md) | Mod, stereo | Boss SL-2 Slicer |
| [Step Filter](effects/lib.step-filter/README.md) | Mod, stereo | Moog Moogerfooger MF-105 MuRF |
| [Worn Tape](effects/lib.worn-tape/README.md) | Mod, stereo | Chase Bliss Warped Vinyl and Generation Loss |
| [Drum Echo](effects/lib.drum-echo/README.md) | Delay, stereo | Binson Echorec |
| [Duck Delay](effects/lib.duck-delay/README.md) | Delay, stereo | TC Electronic 2290 dynamic delay |
| [Ice Echo](effects/lib.ice-echo/README.md) | Delay, stereo | Strymon TimeLine's Ice mode |
| [Multi Tap](effects/lib.multi-tap/README.md) | Delay, stereo | Strymon TimeLine's Pattern mode |
| [Ping Pong](effects/lib.ping-pong/README.md) | Delay, stereo | Strymon TimeLine's Dual mode |
| [RE201](effects/lib.re201/README.md) | Delay, stereo | Roland RE-201 Space Echo |
| [Swell Echo](effects/lib.swell-echo/README.md) | Delay, stereo | Line 6 DL4's Auto-Volume Echo |
| [Bloom](effects/lib.bloom/README.md) | Reverb, stereo | Strymon BigSky's Bloom reverb |
| [Cloud](effects/lib.cloud/README.md) | Reverb, stereo | Strymon BigSky's Cloud reverb |
| [Flange Verb](effects/lib.flange-verb/README.md) | Reverb, stereo | EHX Holy Grail's Flerb setting |
| [Freeze](effects/lib.freeze/README.md) | Reverb, stereo | EHX Freeze and the Superego's auto mode |
| [Gate Verb](effects/lib.gate-verb/README.md) | Reverb, stereo | Strymon BigSky's Nonlinear reverb |
| [Slo](effects/lib.slo/README.md) | Reverb, stereo | Walrus Audio Slö |

(bass): made for bass guitar, voiced and level-matched on bass, and keeping its low end.

Most of them are modeled on well-known pedals. Their names only hint at the originals, as the stock SORAN
firmware's do; each effect's README says which pedal it is modeled on. Product names are trademarks of their
owners, used only to say which pedal an effect was modeled on; this project isn't affiliated with or endorsed by
any of them. The effects are written from scratch; nothing of the originals (code, firmware or recordings) is copied.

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
- **Names.** An effect modeled on a pedal gets a name that hints at it (`Klone`, `Muff`), not the maker's brand or
  the exact product name; its README names the original ("Modeled on the ...").

## Releases

CI publishes two indexes on GitHub Pages:

| Channel | Built from | Index |
|---|---|---|
| Beta | `main`, on every merge | https://jackmechem.github.io/open-stomp-effects/beta/index.json |
| Stable | the newest release tag | https://jackmechem.github.io/open-stomp-effects/stable/index.json |

The Manager's Library tab reads the one for its **Library channel**: **Follow the Manager** (the Manager's update
channel, Settings > About > Updates; the default), **Stable** or **Beta**. A release is a tag named after the
day, `vYYYY.MM.DD` (`v2027.01.15`; a second one that day: `v2027.01.15.2`), on a commit of `main`:

```sh
git tag v2027.01.15 && git push origin v2027.01.15
```

Every deploy builds both channels again from their sources, so a stable index always matches its tag.

The Manager ships with a copy of the stable index and its files, made when the Manager is built, for installing
without a network.

### The index

`index.json` (format 1): `format`, `channel`, `commit`, `date`, `firmware_ref`, and `effects`, each with `id`,
`name`, `kind` (`drive`, `mod`, `delay`, `reverb`), `version`, `author`, `description`, `knobs` (names), `stereo`,
`size` (bytes), `cost` and `cost_stereo` (instructions per 32-sample block; `cost_stereo` null for a mono effect),
`sha256` (of the module file), `source_sha256` (of `effect.h`), `format` and `abi` (the module file's),
`min_firmware` and `min_build` (the first firmware release that loads it), `file` and `url`. New fields may be added
without raising `format`.
