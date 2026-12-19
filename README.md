# Confine

An extreme ambience reverb, from rhythmic echoes to endless washes, as a VST3, AU and CLAP plug-in.

**Status: experimental, early development.** Confine builds as VST3, AU and CLAP. The engine (milestone J1) has just started: a 16-line echo network driven by Size, Spread, Density, Decay, Mix and Bypass. The other parameters are declared but have no effect yet. Do not use it in a real project.

![Confine window mockup](docs/ui/default.png)

## What it aims to do

- One engine for echoes, clusters, dense reverb, swells and frozen tails
- A response curve that shows what each control does, before you hear it
- macOS first; Windows and Linux are built and tested on a best-effort basis

## Build (macOS)

You need Xcode command line tools, CMake 3.22 or later and Ninja.

```bash
git clone --recurse-submodules https://github.com/sybianca/confine.git
cd confine
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
```

The build is a universal binary (arm64 and x86_64). It installs the plug-ins, signed ad hoc, in `~/Library/Audio/Plug-Ins/` (`VST3`, `Components`, `CLAP`). `scripts/validate-macos.sh` runs `auval`, pluginval and clap-validator on them.

`build/macos-release/tools/confine-render/confine-render in.wav out.wav --set decay=8` renders a WAV file offline and prints the peak, RMS and measured decay time.

Windows and Linux are built and tested in CI (`.github/workflows/ci.yml`) without any guarantee of use.

## Documents

The design documents are in French. Code, comments and commits are in English.

| File | Content |
| --- | --- |
| [docs/SPEC.md](docs/SPEC.md) | Behaviour, parameters, measurable thresholds |
| [docs/BACKLOG.md](docs/BACKLOG.md) | Milestones and user stories |
| [docs/PROMPTS.md](docs/PROMPTS.md) | Prompts used to work with Claude Code |
| [docs/ui/mockup.html](docs/ui/mockup.html) | Interactive mockup; download it and open it in a browser |
| [docs/prototype/fdn.cpp](docs/prototype/fdn.cpp) | Offline prototype of the delay network |
| [docs/adr/](docs/adr/) | Decision records |

## Licence

[AGPL-3.0-only](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).

Confine is a personal, non-commercial experiment. It is not affiliated with or endorsed by Eventide or Valhalla DSP. Product names belong to their owners.
