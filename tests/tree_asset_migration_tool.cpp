#include <iostream>
#include <string>
#include <vector>

#include "src/world/trees/document/TreeAssetBindingMigration.hpp"

// Minimal CLI entry point: parse nothing here; the migration subsystem owns
// argument handling, deterministic output and exit codes.
int main(int argc, char** argv) {
    std::vector<std::string> arguments;
    arguments.reserve(argc > 1 ? static_cast<size_t>(argc - 1) : 0u);
    for (int i = 1; i < argc; ++i) arguments.emplace_back(argv[i]);
    return TreeAssetBindingMigration::run(arguments, std::cout, std::cerr);
}
