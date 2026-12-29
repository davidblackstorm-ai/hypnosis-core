# HYPNOSIS CORE

[Versione italiana](README.it.md)

An audio effect by VOLT MACHYNE for hypnotic techno: slow, never-repeating micro-movement, a mono rumble
generator that follows your kick, and one macro that builds tension. VST3 and standalone for Windows,
VST3, AU and standalone for macOS. Zero reported latency, no network access, no account.

Signal path: input → Hypnotic Engine → Rumble Shaper → Tension → Output → A/B.

## Status

- **Windows:** tested in Ableton Live 12.4: sound, sidechain, project BPM, A/B, automation, saving.
- **macOS: beta.** It is built and checked automatically, but it has not been tested in Ableton Live or Logic Pro yet.

## Controls

| Control | What it does |
|---|---|
| HYPNOSIS, RATE | Amount and speed (0.1-5 Hz) of the movement driven by a Lorenz attractor |
| PITCH MOD, PHASE | How much the movement acts on pitch (never more than ±4 cents) and on phase |
| CHAOS MODE | Adds a second, faster orbit |
| SYNC | Locks the rate to musical divisions of the project tempo |
| MIX, CROSSOVER, CUTOFF | Rumble level, the band that feeds it (120-300 Hz) and its low-pass filter (60-400 Hz) |
| PHASE ALIGN, SUB PHASE LOCK | Rotates the rumble phase; the lock measures the kick and keeps the rumble in phase |
| DUCKING | Makes room for the kick |
| CAVITY: CONCRETE / STEEL / BUNKER | Resonances of three spaces |
| TENSION | Drive, tempo echoes, width and closing filter on one knob |
| OUTPUT | -24 to +12 dB. There is no limiter |
| OVERSAMPLE 4X | Cleaner saturation, more CPU |
| MIDI | Incoming notes drive the ducking |
| SC: AUTO / INTERNAL / EXTERNAL | Where the ducking key comes from |
| A / B | A = plugin, B = untouched original |

48 factory presets in six banks, plus your own (Save, Rename, Delete to Trash, Import, Export).
Double-click resets a control, Shift is for fine moves, click a number to type a value.

## Sidechain in Ableton Live

1. Put HYPNOSIS CORE (VST3) on the track to be processed.
2. In the title bar of the device open the Sidechain section, switch it on and choose the kick track under
   "Audio From".
3. Leave SC on AUTO: the plugin uses its own input until real signal arrives on the sidechain, then follows
   the kick. EXTERNAL uses only the sidechain; INTERNAL ignores it. With "No Input" selected, AUTO keeps
   working on the internal signal.

To use notes instead: on a MIDI track set "MIDI To" to the track that hosts the plugin, choose
HYPNOSIS CORE in the box below, and switch MIDI on in the plugin.

## Installation

**Windows 10/11, 64 bit.** If the release page offers an installer, run it. If you build the plugin
yourself, copy the whole `HYPNOSIS CORE.vst3` folder to `C:\Program Files\Common Files\VST3` and rescan.

**macOS (beta).** Intel with macOS 10.13 or later, Apple Silicon with macOS 11 or later. Copy
`HYPNOSIS CORE.vst3` to `~/Library/Audio/Plug-Ins/VST3` and `HYPNOSIS CORE.component` to
`~/Library/Audio/Plug-Ins/Components`.

**The Mac build is not signed with an Apple certificate and is not notarised**: it only has an ad-hoc
signature, so macOS blocks it the first time. Following
[Apple's instructions](https://support.apple.com/102445): try to open it once, then go to System Settings >
Privacy & Security, scroll to Security and click "Open Anyway". Check the published SHA-256 first, and do not
turn off Gatekeeper. The package contains step-by-step instructions.

The AU is of type `aufx` (effect), so Logic Pro lists it among the normal audio effects. In Logic the MIDI
switch therefore receives no notes. The audio sidechain is supported by design but has not been tested in Logic.

## Building

You need CMake 3.22 or later and [JUCE 9.0.1](https://github.com/juce-framework/JUCE/tree/9.0.1)
in a folder of your choice. Nothing is downloaded automatically.

    # Windows, Visual Studio 2022
    cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DJUCE_LOCAL_DIR=<JUCE folder>
    cmake --build build --config Release

    # macOS, Xcode 16.4, universal
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_LOCAL_DIR=<JUCE folder>
    cmake --build build

The plugins are in `build/HypnosisCore_artefacts/Release`. The three test programs (`DspTests`,
`PluginTests`, `GraficaTests`) are run from the main folder; on macOS or in Git Bash you can use
`strumenti/esegui_prove.sh`. Code comments and test output are in Italian.

## Automatic Mac build

`.github/workflows/macos.yml` builds a universal binary on an Intel Mac and runs the tests there, then tests
the same package on Apple Silicon. It checks the AU with `auval` and the plugins with pluginval at level 10,
and leaves the package among the artifacts of the run. For the AU only, two pluginval warnings are accepted
and always shown in the summary: "Current program is -1" and "Disabling non-main buses failed". They come
from how JUCE hosts Audio Units. CPU-time tests keep their original limits, but on shared machines a failure of those alone is
shown as a warning. These are automated checks: they do not replace a listening test in a real DAW.

## Licence

Copyright (C) 2026 VOLT MACHYNE. Source code under the GNU Affero General Public License, version 3: see
[LICENSE](LICENSE). It comes without any warranty. The VOLT MACHYNE name and logo are excluded: see
[MARCHI-TRADEMARKS.md](MARCHI-TRADEMARKS.md). Third-party licences: [LICENZE-TERZI](LICENZE-TERZI/LEGGIMI-README.md).
