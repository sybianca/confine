# Third-party components

Every dependency, fonts included, is listed here with its version and licence. Pinned versions and the reasons for them are in [ADR 0001](docs/adr/0001-versions-des-dependances.md).

## Built into the plug-in

| Component | Version | Licence | Used in |
| --- | --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.7 (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`) | AGPL-3.0 (dual-licensed; Confine uses the AGPL terms) | `libs/JUCE`, plug-in and tests |
| [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk), bundled with JUCE | 3.8.0 | MIT, Copyright (c) 2025 Steinberg Media Technologies GmbH | VST3 format |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | `main` at `cacbc07d54a86f35c2c4430ab37cdb57b6b746da` | MIT, Copyright 2019-2020 Paul Walker | CLAP format |
| [clap](https://github.com/free-audio/clap), submodule of clap-juce-extensions | 1.2.10 (`195b42a004144fab0b3cf95e9c067187d15365b7`) | MIT | CLAP format |
| [clap-helpers](https://github.com/free-audio/clap-helpers), submodule of clap-juce-extensions | `a380c978f429103e08afc1d17e9efbf3e3c96ee2` | MIT, Copyright (c) 2021 Alexandre Bique | CLAP format |
| [IBM Plex Sans](https://github.com/IBM/plex) | Fontsource 5.3.1 | OFL-1.1, Copyright IBM Corp., Reserved Font Name "Plex" | `docs/ui/mockup.html` |
| [IBM Plex Sans](https://github.com/IBM/plex) | 2.0.0 (`@ibm/plex-sans@2.0.0`) | OFL-1.1, Copyright IBM Corp., Reserved Font Name "Plex"; licence text in `ui/fonts/OFL.txt` | `ui/fonts/IBMPlexSans-Regular.ttf`, `ui/fonts/IBMPlexSans-SemiBold.ttf`, embedded in the plug-in |

## Tests only

| Component | Version | Licence | Used in |
| --- | --- | --- | --- |
| [Catch2](https://github.com/catchorg/Catch2) | 3.16.1 (`08092139210881f01a34e60c5f2fd6afa0ea4024`) | BSL-1.0 | `libs/Catch2`, `tests/` |

## Documentation only

| Component | Version | Licence | Used in |
| --- | --- | --- | --- |
| [Preact](https://github.com/preactjs/preact) | 10.29.8 | MIT, Copyright (c) 2015-present Jason Miller | `docs/ui/mockup.html` |

## Development tools, not distributed

Installed on the developer's machine to validate the plug-in. Nothing from them is in this repository or in the binaries.

| Tool | Version | Licence |
| --- | --- | --- |
| [pluginval](https://github.com/Tracktion/pluginval) | 1.0.4 | GPL-3.0 |
| [clap-validator](https://github.com/free-audio/clap-validator) | 0.4.1 | MIT |
| `auval` | macOS system tool | Apple |

## Continuous integration, not distributed

Used by `.github/workflows/ci.yml` to shorten builds. Nothing from them is in the binaries.

| Tool | Version | Licence |
| --- | --- | --- |
| [ccache](https://github.com/ccache/ccache) | the one Homebrew and Ubuntu provide | GPL-3.0-or-later |
| [actions/cache](https://github.com/actions/cache) | v6 | MIT |

Full licence texts of the files kept in the repository are in [`docs/licenses/`](docs/licenses/).
