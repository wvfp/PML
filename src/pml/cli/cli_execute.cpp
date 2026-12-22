// ==========================================================================================================================================================================================================================================═
// PML CLI — Execution mode implementation
//
// Ported from pml/repl.py.  Provides file execution, JSON output, and REPL
// mode dispatch.
// ==========================================================================================================================================================================================================================================═

#include "cli_execute.h"
#include "cli_shared.h"
#include "cli_errors.h"

#include "pml/api/api.h"
#include "pml/core/error.h"
#include "pml/graphics/output_path.h"
#include "pml/layer/composition.h"
#include "pml/layer/layer_builtins.h"
#include "pml/core/source_manager.h"
#include "repl.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// File execution mode
// ==========================================================================================================================================================================================================================================═

int run_file_mode(const CLIOptions& opts, PMLRuntime& runtime)
{
    // Propagate CLI output directory to the runtime context so that
    // (render ...) respects the -o flag.
    if (!opts.output_dir.empty()) {
        runtime.context().output_dir = absolute_path(opts.output_dir);
    }

    auto result = runtime.execute_file(opts.file);

    if (!result.success) {
        if (result.error.has_value()) {
            const auto& err = *result.error;
            std::string type = err.value("type", "Error");
            std::string msg = err.value("message", "Unknown error");

            // Check if it's a file-not-found type of error
            if (type == "ResourceError" &&
                msg.find("Cannot open file") != std::string::npos) {
                std::cerr << "Error: file not found: " << opts.file << std::endl;
            } else {
                print_render_error(err);
            }
        } else {
            std::cerr << "Error: execution failed" << std::endl;
        }
        return 1;
    }

    // Auto-render registered compositions that the script did not render
    // itself, using the same absolute output directory as inline renders.
    if (!opts.output_dir.empty()) {
        const auto& rendered = runtime.context().rendered_compositions;
        for (const auto& comp : runtime.compositions()) {
            if (!comp) continue;
            if (std::find(rendered.begin(), rendered.end(), comp->name()) != rendered.end()) {
                continue;
            }
            auto render_result =
                render_composition_to_disk(*comp, runtime.context().output_dir);
            if (!render_result) {
                print_render_error(error_to_dict(render_result.error()));
                return 1;
            }
        }
    }

    return 0;
}

// ==========================================================================================================================================================================================================================================═
// JSON output mode
// ==========================================================================================================================================================================================================================================═

int run_json_mode(const CLIOptions& opts, PMLRuntime& runtime)
{
    if (!opts.output_dir.empty()) {
        runtime.context().output_dir = absolute_path(opts.output_dir);
    }

    // Redirect stdout during execution so (print ...) output doesn't
    // pollute the JSON response. Captured output is optionally included
    // as a "messages" field.
    auto old_buf = std::cout.rdbuf();
    std::ostringstream capture_buf;
    std::cout.rdbuf(capture_buf.rdbuf());

    auto r = runtime.execute_file(opts.file);

    // Restore stdout before writing JSON
    std::cout.rdbuf(old_buf);

    auto j = r.to_json();
    std::string captured = capture_buf.str();
    if (!captured.empty()) {
        j["messages"] = std::move(captured);
    }
    std::cout << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << std::endl;

    return r.success ? 0 : 1;
}

// ==========================================================================================================================================================================================================================================═
// Check mode (validate only)
// ==========================================================================================================================================================================================================================================═

int run_check_mode(const CLIOptions& opts, PMLRuntime& runtime)
{
    // Read the file
    std::ifstream file(opts.file);
    if (!file.is_open()) {
        std::cerr << "Error: file not found: " << opts.file << std::endl;
        return 1;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    std::string source = std::move(ss).str();

    // Validate without executing — collects ALL errors. validate() caches the
    // source in the runtime context for snippet display.
    auto result = runtime.validate(source, opts.file);

    if (result.valid) {
        std::cout << "No errors found." << std::endl;
        return 0;
    }

    if (opts.json) {
        // JSON output for check mode
        nlohmann::json j;
        j["success"] = false;
        j["file"] = opts.file;
        nlohmann::json err_list = nlohmann::json::array();
        for (const auto& e : result.errors) {
            err_list.push_back(e);
        }
        j["errors"] = std::move(err_list);
        j["count"] = result.errors.size();
        std::cout << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << std::endl;
    } else {
        // Human-readable output using the rich error formatter
        std::cerr << std::format("Found {} error(s) in {}:\n",
                                 result.errors.size(), opts.file);
        for (size_t i = 0; i < result.errors.size(); ++i) {
            if (result.errors.size() > 1) {
                std::cerr << std::format("\n--- Error {} of {} ---\n",
                                         i + 1, result.errors.size());
            }
            // Reconstruct using the shared error model and use rich formatting
            PMLException exc = error_from_dict(result.errors[i]);
            std::cerr << format_error_with_source(exc, get_global_source_manager());
        }
    }

    return 1;
}

// ==========================================================================================================================================================================================================================================═
// REPL mode
// ==========================================================================================================================================================================================================================================═

int run_repl_mode(PMLRuntime& runtime)
{
    // Enter interactive REPL (stdlib is already loaded by PMLRuntime)
    run_repl(runtime);
    return 0;
}

}  // namespace pml
