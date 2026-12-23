// ==========================================================================================================================================================================================================================================═
// PML CLI — Entry Point
//
// Ported from pml/repl.py.  Provides:
//   - File execution:      pml file.pml
//   - Interactive REPL:    pml
//   - Watch mode:          pml file.pml --watch
//   - JSON output:         pml file.pml --json
//   - Output directory:    pml file.pml -o ./output
//
// Execution modes are split into:
//   cli_execute.cpp  — file / JSON / REPL modes
//   cli_watch.cpp    — watch mode (platform-specific)
//   cli_errors.cpp   — error formatting
// ==========================================================================================================================================================================================================================================═

#include "cli_shared.h"
#include "cli_errors.h"
#include "cli_execute.h"
#include "cli_watch.h"
#include "cli_project.h"

#include "pml/api/api.h"
#include "pml/api/context.h"
#include "pml/core/version.h"
#include "pml/graphics/output_path.h"
#include "pml/layer/layer_builtins.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

// ==========================================================================================================================================================================================================================================═
// Argument parsing
// ==========================================================================================================================================================================================================================================═

static CLIOptions parse_args(int argc, char* argv[])
{
    CLIOptions opts;
    bool file_seen = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            opts.help = true;
        } else if (arg == "-o" || arg == "--output-dir") {
            if (i + 1 < argc) {
                opts.output_dir = argv[++i];
            } else {
                std::cerr << "Error: --output-dir (-o) requires a directory path argument."
                          << std::endl;
                std::exit(1);
            }
        } else if (arg == "-w" || arg == "--watch") {
            opts.watch = true;
        } else if (arg == "--json") {
            opts.json = true;
        } else if (arg == "--scene") {
            opts.scene = true;
        } else if (arg == "--stdin") {
            opts.stdin_input = true;
        } else if (arg == "--filename") {
            if (i + 1 < argc) {
                opts.stdin_filename = argv[++i];
            } else {
                std::cerr << "Error: --filename requires a path argument." << std::endl;
                std::exit(1);
            }
        } else if (arg == "--check") {
            opts.check = true;
        } else if (arg[0] == '-') {
            std::cerr << "Error: unknown option: " << arg << std::endl;
            std::exit(1);
        } else if (!file_seen) {
            opts.file = arg;
            file_seen = true;
        } else {
            std::cerr << "Error: unexpected argument: " << arg << std::endl;
            std::exit(1);
        }
    }

    if (opts.stdin_input && file_seen) {
        std::cerr << "Error: --stdin cannot be combined with a file argument." << std::endl;
        std::exit(1);
    }
    if (opts.stdin_input && opts.watch) {
        std::cerr << "Error: --stdin cannot be combined with --watch." << std::endl;
        std::exit(1);
    }
    if (!opts.stdin_filename.empty() && !opts.stdin_input) {
        std::cerr << "Error: --filename requires --stdin." << std::endl;
        std::exit(1);
    }

    return opts;
}

// ==========================================================================================================================================================================================================================================═
// Help output
// ==========================================================================================================================================================================================================================================═

static void print_help(const char* prog)
{
    std::printf(
        "PML — Picture Markup Language v%s\n"
        "\n"
        "Usage: %s [file] [options]\n"
        "\n"
        "Arguments:\n"
        "  file                    PML source file to execute (omit for REPL)\n"
        "\n"
        "Options:\n"
        "  -o, --output-dir DIR    Output directory for rendered files\n"
        "  -w, --watch             Watch file for changes and re-execute\n"
        "      --json              Output results as JSON\n"
        "      --scene             Emit an editor-protocol scene document (implies --json)\n"
        "      --stdin             Read PML source from standard input\n"
        "      --filename PATH     Logical filename for --stdin (imports, spans, diagnostics)\n"
        "      --check             Validate file for errors without executing\n"
        "  -h, --help              Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s                      Start interactive REPL\n"
        "  %s hello.pml            Execute hello.pml\n"
        "  %s hello.pml -o ./out   Execute and render to ./out/\n"
        "  %s hello.pml --watch    Watch and re-execute on changes\n"
        "  %s hello.pml --json     Output execution results as JSON\n"
        "  %s hello.pml --json --scene  Emit editor-protocol document (pml.editor/1)\n"
        "  %s --stdin --filename hello.pml --scene  Execute buffer from stdin using its real path\n"
        "  %s hello.pml --check    Validate hello.pml for errors\n",
        pml::kVersion, prog, prog, prog, prog, prog, prog, prog, prog, prog);
}

// ==========================================================================================================================================================================================================================================═
// Main entry point
// ==========================================================================================================================================================================================================================================═

int main(int argc, char* argv[])
{
    if (argc >= 2 && std::string(argv[1]) == "project") {
        return pml::run_project_cli(argc, argv);
    }

    auto opts = parse_args(argc, argv);

    if (opts.help) {
        print_help(argv[0]);
        return 0;
    }

    // Create the PML runtime and activate its context for the whole CLI
    // session so error formatting and source lookups resolve to the runtime's
    // own SourceManager (single source cache, no extra CLI globals).
    pml::PMLRuntime runtime;
    pml::PMLContextScope ctx_scope(runtime.context());

    if (!opts.output_dir.empty()) {
        runtime.context().output_dir = pml::absolute_path(opts.output_dir);
    }

    if (opts.file.empty() && !opts.stdin_input) {
        // REPL mode
        return pml::run_repl_mode(runtime);
    }

    if (opts.check) {
        // Validation/check mode — report all errors without executing
        return pml::run_check_mode(opts, runtime);
    }

    if (opts.watch) {
        // Watch mode — auto-rerun on file change
        return pml::run_watch_mode(opts, runtime);
    }

    if (opts.scene) {
        // Editor-protocol JSON document mode
        return pml::run_scene_mode(opts, runtime);
    }

    if (opts.json) {
        // JSON output mode
        return pml::run_json_mode(opts, runtime);
    }

    // Default file execution mode
    return pml::run_file_mode(opts, runtime);
}
