# Architecture

This repository holds one plugin. Everything the ASP plugins share comes from
[asp-framework](https://github.com/cloudsp-audio/asp-framework), a git submodule in `framework/`.

```
core/devices/june-16th/        the sound model (plain C++20, no JUCE)
plugins/devices/june-16th/     the plugin a DAW loads
  PluginProcessor.*                wrapper: parameters, state, oversampling, A/B, presets
  parameters/                      parameter list and factory preset order
  presets/                         factory presets (embedded in the plugin)
  ui/                              front panel
  artwork/                         front panel graphics (SVG)
  manual/                          user manual
tests/                           device tests (optional, ASP_BUILD_TESTS=ON)
framework/                       asp-framework (submodule)
```

## The sound model

`core/devices/june-16th/` holds the chorus:

1. `June16th` - joins the parts, smooths control changes and implements the framework's
   `DeviceProcessor` interface. `June16thParameters.h` lists the parameters.
2. `Lfo` and `DelayLaw` - how the two delay times move, in opposite directions.
3. `SampledCopy` - the chorus copies the plugin plays: bass cut, soft distortion, delay line and
   treble cut. Its values were fitted to measurements of an existing software chorus.
4. `InputNoise` and `NoiseGate` - the circuit noise and the gate that mutes it.
5. `MixLaw` - the balance of direct sound and copies (Dry/Wet).

`WetLine`, `FilterModes`, `CircuitValues` and `ChipValues` are the circuit-calculated version of the
copy. The plugin does not use it by default; a setting in `June16thConfig.h` selects it.

## The plugin

`PluginProcessor` turns the model into a JUCE plugin. The framework adds trims, dry/wet mix,
oversampling (1x, 2x, 4x), A/B compare, presets and the top bar. Parameter IDs and the plugin
identity (codes, bundle and CLAP IDs) never change between versions, so saved sessions keep
working.

## Build

The top-level `CMakeLists.txt` points `ANALOG_FRAMEWORK_DIR` at `framework/`, gets JUCE and
clap-juce-extensions through `framework/cmake/AspDependencies.cmake`, adds the framework's core
library plus this repository's model sources, and then adds `plugins/devices/june-16th/`.
