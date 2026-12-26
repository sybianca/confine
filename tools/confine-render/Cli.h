// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

#include "Analysis.h"
#include "Engine.h"

namespace confine::render
{

// confine-render in.wav out.wav [--set id=value]... [--block N] [--bpm N] [--side key.wav]
// --side feeds the side-chain, heard by the ducking when duck_source is Sidechain.
// Writes a stereo 32-bit float WAV and prints a JSON report of the output on `out`.
// Exit codes: 0 done, 1 file error, 2 usage error.
using BlockObserver = std::function<void (const Engine&, int)>;
int runCli (const std::vector<std::string>& args, std::ostream& out, std::ostream& err, const BlockObserver& onBlock = {});

} // namespace confine::render
