# Confine

An extreme ambience reverb, from rhythmic echoes to endless washes, as a VST3, AU and CLAP plug-in.

**Status: design stage.** There is nothing to build yet. The specifications, the interface mockup and an offline DSP prototype are in `docs/`.

![Confine window mockup](docs/ui/default.png)

## What it aims to do

- One engine for echoes, clusters, dense reverb, swells and frozen tails
- A response curve that shows what each control does, before you hear it
- macOS first; Windows and Linux are built and tested on a best-effort basis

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
