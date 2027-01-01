# ASP June-16th Chorus

![ASP June-16th Chorus plugin window](plugins/devices/june-16th/manual/images/plugin.png)

**[Download](https://cloudsp.gumroad.com/l/asp-june-16th)** · VST3 and CLAP · Windows, macOS, Linux

A stereo chorus with three types, as a free audio plugin (VST3 and CLAP).
**Inspired by the chorus of the Roland Juno-60.**

- **ASP** stands for **Analog Simulation Project**: a series of plugins by ClouDSP that model
  classic analog studio equipment.
- **June-16th Chorus** is our model of that kind of chorus: three buttons that turn a plain, flat
  sound into a wide, warm and moving one.
- The name is our own. The plugin is an independent model and is not made or endorsed by any
  hardware maker.

## What it does

- **I** is a slow, soft shimmer, about one movement every 2 seconds.
- **II** is the same kind of movement but faster, about one every 1.2 seconds.
- **I+II** is a fast wobble, about 10 every second, close to vibrato or a rotating speaker.
- **Dry/Wet** goes from shimmer through chorus to vibrato; **Width** from mono to extra wide.
- **Noise** adds the soft noise of the old circuit, and **Gate** mutes it while nothing is playing.
- **Mono Input** mixes the input to mono first, or leaves your stereo input stereo.
- Input and output trims, a separate Mix, A/B compare and 12 factory presets plus Default.
- Optional oversampling (1x, 2x or 4x), with separate settings for playback and rendering, and no
  added latency.

## How it was made

- The layout of the model follows the circuit: two delayed copies whose delay times move in
  opposite directions, filtered, softly distorted and mixed with the direct sound.
- The movement, tone, copy level, distortion and noise were then fitted to measurements of an
  existing software chorus. The result is a compact model of that sound, not a simulation of every
  part.
- We measured no hardware unit, so we do not claim how close it is to one. Old units also differ
  from each other.

## How it measures

These graphs show what the plugin does, measured on its own sound engine at 48 kHz with every trim
at 0 dB. The settings are printed under each title, so you can set the same on your own copy.

**1. How does the pitch move in the three chorus types?**

![Pitch movement of the three types](plugins/devices/june-16th/manual/images/comparison-1-pitch-movement.png)

Above the middle line the left copy is a little sharp, below it a little flat. The right copy does the opposite.

**2. How wide does the sound get when you move Width?**

![Stereo width against the Width fader](plugins/devices/june-16th/manual/images/comparison-2-width.png)

The higher the line, the more left and right differ. At -100 % the output is mono.

**3. How does Dry/Wet change the tone?**

![Tone at different Dry/Wet settings](plugins/devices/june-16th/manual/images/comparison-3-tone.png)

The copies are darker than the direct sound: at 100 % Dry/Wet, 10 kHz is about 6.5 dB quieter.

**4. How much louder does the chorus make the sound?**

![Loudness change against Dry/Wet](plugins/devices/june-16th/manual/images/comparison-4-loudness.png)

At 50 % types I and II add about 1 dB and I+II about 1.6 dB. Turn Out down to match.

**5. What does the Gate do to the noise when the music stops?**

![Noise after the music stops, Gate off and on](plugins/devices/june-16th/manual/images/comparison-5-noise-and-gate.png)

With the Gate off the noise stays in the pause. With it on, the noise is gone in less than a tenth of a second.

**6. How much distortion does it add as you push the level?**

![Distortion against input level](plugins/devices/june-16th/manual/images/comparison-6-distortion.png)

At normal levels it is heard as warmth, if at all. More input gives more of it.

Each graph is explained in the [user manual](plugins/devices/june-16th/manual/manual.md#10-how-it-measures).

Version: 1.0.0. User manual: [manual.md](plugins/devices/june-16th/manual/manual.md).

## Formats and platforms

| | Windows 10/11 (x64) | macOS 12+ | Linux (x64) |
|---|---|---|---|
| VST3 | yes | yes | yes |
| CLAP | yes | yes | yes |

## Download

Download the plugin from [Gumroad](https://cloudsp.gumroad.com/l/asp-june-16th). It is free: enter 0,
or pay what you like.

The [Releases](https://github.com/cloudsp-audio/asp-june-16th/releases) page has the list of
changes and the PDF manual for each version.

### macOS: first start

The Mac builds are signed, but not yet with a paid Apple developer certificate, so macOS marks a
downloaded copy as "from an unidentified developer". After copying the plugin into your plugin
folder, clear that mark once in Terminal:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ASP June-16th Chorus.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"ASP June-16th Chorus.clap"
```

A plugin you build yourself on your own Mac does not need this.

<details>
<summary><b>Build from source</b> (for developers)</summary>

You need:

- CMake 3.25 or newer and Git.
- A C++20 compiler: Visual Studio 2022 or newer (Windows), Xcode 14 or newer (macOS), GCC 11+ or
  Clang 14+ (Linux).
- Python 3 (optional, for `scripts/build.py`).

JUCE is downloaded automatically (version 9.0.5). If you already have JUCE, set the `JUCE_DIR`
environment variable to its folder to skip the download.

The shared code lives in a second repository,
[asp-framework](https://github.com/cloudsp-audio/asp-framework), included here as a git submodule
in `framework/`. Clone with `--recursive` so it comes along. If you cloned without it, run
`git submodule update --init --recursive`.

### Windows

Open "Developer PowerShell for VS" (or any terminal where `cmake` and `git` work), then:

```
git clone --recursive https://github.com/cloudsp-audio/asp-june-16th.git
cd asp-june-16th
cmake -B build
cmake --build build --config Release --parallel 4
```

### macOS

```
git clone --recursive https://github.com/cloudsp-audio/asp-june-16th.git
cd asp-june-16th
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Linux

Install the packages JUCE needs first (Ubuntu/Debian):

```
sudo apt-get update
sudo apt-get install -y build-essential cmake git libasound2-dev libjack-jackd2-dev \
  libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev
```

Then:

```
git clone --recursive https://github.com/cloudsp-audio/asp-june-16th.git
cd asp-june-16th
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Where the plugins end up

```
build/plugins/devices/june-16th/june_16th_plugin_artefacts/Release/VST3/ASP June-16th Chorus.vst3
build/plugins/devices/june-16th/june_16th_plugin_artefacts/Release/CLAP/ASP June-16th Chorus.clap
```

Copy them into your plugin folder:

| | VST3 | CLAP |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

### Options

| Option | Default | Meaning |
|---|---|---|
| `ASP_BUILD_TESTS` | `OFF` | Also build the device tests (downloads Catch2). Run them with `ctest --test-dir build -C Release`. |
| `JUCE_DIR` | empty | Path to a JUCE checkout. Empty means "download JUCE 9.0.5". |

Or use the script, which runs the same commands: `python scripts/build.py` (add `--tests` for the
tests).

</details>

## Contributing

Issues and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first.
`main` holds the released versions; `develop` holds the next one.

## Licence

GNU Affero General Public License version 3 (AGPL-3.0), see [LICENSE](LICENSE). Third-party code
and its licences are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Independence and trademarks

ASP June-16th Chorus is an independent work by ClouDSP. "Inspired by" means only this: we studied
publicly available information about how the original hardware works, measured the output of
existing software, and wrote our own model.

- It is not made, licensed, sponsored or endorsed by the maker of the original hardware or by any
  other company, and ClouDSP has no connection to them.
- It contains no code, artwork or other material from any hardware or plugin maker. The code, the
  graphics and the name are our own.
- It does not claim to be the original hardware or an official version of it.

Roland and Juno-60 are trademarks of their owner, named here only to say which hardware inspired this plugin.
VST is a registered trademark of Steinberg Media Technologies GmbH.
