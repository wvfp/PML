#pragma once

// ==========================================================================================================================================================================================================================================═
// PML CLI — Shared declarations
//
// Types, globals, and forward declarations shared across the CLI module.
// ==========================================================================================================================================================================================================================================═

#include "pml/core/source_manager.h"

#include <string>

namespace pml {
struct PMLException;
}  // namespace pml

// ==========================================================================================================================================================================================================================================═
// CLI options struct
// ==========================================================================================================================================================================================================================================═

struct CLIOptions {
    std::string file;             ///< File to execute (empty = REPL mode)
    std::string output_dir;       ///< -o / --output-dir
    bool watch{false};            ///< -w / --watch
    bool json{false};             ///< --json
    bool scene{false};            ///< --scene (editor-protocol document; requires --json)
    bool check{false};            ///< --check (validate only, no execution)
    bool stdin_input{false};      ///< --stdin (read source from standard input)
    std::string stdin_filename;   ///< --filename (logical path for --stdin)
    bool help{false};             ///< -h / --help
};
