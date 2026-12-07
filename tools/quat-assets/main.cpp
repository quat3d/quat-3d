// quat-assets: the asset database's command line (ROADMAP E2.3). The work is
// engine::pack::run_assets_cli (include/engine/pack/assets_cli.hpp); this entry
// point only forwards the arguments.

#include <iostream>
#include <string>
#include <vector>

#include "engine/pack/assets_cli.hpp"

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return engine::pack::run_assets_cli(args, std::cout, std::cerr);
}
