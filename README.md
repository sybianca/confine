# Confine

An extreme ambience reverb, from rhythmic echoes to endless washes, as a VST3, AU and CLAP plug-in.

**Status: experimental.** The engine and the window are complete for a first personal use. It has been tried by hand on one Mac, in Ableton Live and Reaper. Keep a copy of any project you care about.

![Confine window, design mockup](docs/ui/default.png)

*Design mockup of the window, not a screenshot of the plug-in.*

## What it does

- One engine for echoes, clusters, dense reverb, swells and frozen tails
- A response curve that shows what the controls do
- **Space and time:** Pre-delay and Size (both can follow the host tempo), Spread, Density, Decay up to infinity, Freeze
- **Shape:** from a reverse swell to a slow bloom
- **Motion and tone:** Rate, Depth, Low and High decay, Low and High cut, Width
- **Character:** Swirl (chorus that builds up), Shimmer (octave up), Heat (saturation that can sustain itself), Sweep (resonant moving filter)
- 24 factory presets, your own presets, A/B comparison and a Mix lock

[How the engine works](docs/engine.md), with a diagram and the formulas.

## Build and install (macOS)

You need Xcode command line tools, CMake 3.22 or later and Ninja. There are no binary releases.

```bash
git clone --recurse-submodules https://github.com/sybianca/confine.git
cd confine
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
```

The build is a universal binary (arm64 and x86_64) for macOS 11 or later. **Building installs the plug-ins**, signed ad hoc, and replaces any earlier copy:

| Format | Folder |
| --- | --- |
| VST3 | `~/Library/Audio/Plug-Ins/VST3/` |
| Audio Unit | `~/Library/Audio/Plug-Ins/Components/` |
| CLAP | `~/Library/Audio/Plug-Ins/CLAP/` |

Then restart your host or rescan its plug-ins. To uninstall, delete `Confine` from these three folders.

## Tools

`build/macos-release/tools/confine-render/confine-render in.wav out.wav --set decay=8` renders a WAV file offline and prints the peak, RMS and measured decay time. Add `--side key.wav --set duck=100 --set duck_source=Sidechain` to duck the effect under a second file.

In a host, route the other track to Confine's side-chain input and set Duck source to Sidechain. The ducking settings have no control in the window yet: use the host's parameter view.

`cmake --build --preset macos-release --target confine-bench` builds a benchmark of the engine's load.

`scripts/validate-macos.sh` runs `auval`, pluginval and clap-validator on the installed plug-ins. It expects pluginval in `/Applications` and clap-validator on the `PATH`.

## Known limits

- Hosts: tried by hand in Ableton Live 11.3 (VST3 and AU) and Reaper 7.86 (VST3, AU and CLAP). No other host has been tried. Ableton Live does not load CLAP.
- The plug-ins are not notarised: they are meant to be built on the machine that runs them.
- Windows and Linux are built and tested in CI (`.github/workflows/ci.yml`), without any guarantee of use.
- Load has been measured on one Mac only.
- An infinite tail, a frozen one, or one that Heat sustains keeps using CPU. Otherwise the effect sleeps once it is silent.
- Short rooms are the least distinctive sound of this engine.

## Documents

The design documents are in French. Code, comments and commits are in English.

| File | Content |
| --- | --- |
| [docs/engine.md](docs/engine.md) | How the engine works (in English) |
| [docs/SPEC.md](docs/SPEC.md) | Behaviour, parameters, measurable thresholds |
| [docs/BACKLOG.md](docs/BACKLOG.md) | Milestones and user stories |
| [docs/PROMPTS.md](docs/PROMPTS.md) | Prompts used to work with Claude Code |
| [docs/ui/mockup.html](docs/ui/mockup.html) | Interactive mockup; download it and open it in a browser |
| [docs/prototype/fdn.cpp](docs/prototype/fdn.cpp) | Offline prototype of the delay network |
| [docs/adr/](docs/adr/) | Decision records |

## Licence

[AGPL-3.0-only](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).

Confine is a personal, non-commercial experiment. It is not affiliated with or endorsed by Eventide or Valhalla DSP. Product names belong to their owners.
