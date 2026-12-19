// SPDX-License-Identifier: AGPL-3.0-only
#include <iostream>

#include "Cli.h"

int main (int argc, char** argv)
{
    return confine::render::runCli (std::vector<std::string> (argv, argv + argc), std::cout, std::cerr);
}
