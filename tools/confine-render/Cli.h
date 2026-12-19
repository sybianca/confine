// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <iosfwd>
#include <string>
#include <vector>

#include "Analysis.h"

namespace confine::render
{

// confine-render in.wav out.wav [--set id=value]... [--block N]
// Writes a stereo 32-bit float WAV and prints a JSON report of the output on `out`.
// Exit codes: 0 done, 1 file error, 2 usage error.
int runCli (const std::vector<std::string>& args, std::ostream& out, std::ostream& err);

} // namespace confine::render
