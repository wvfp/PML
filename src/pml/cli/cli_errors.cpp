// ==========================================================================================================================================================================================================================================═
// PML CLI — Error formatting implementation
//
// Ported from pml/repl.py.  Provides structured error display with source
// snippets, JSON error serialization with call-stack and range info,
// and multi-error support.
// ==========================================================================================================================================================================================================================================═

#include "cli_errors.h"
#include "cli_shared.h"

#include "pml/api/api.h"
#include "pml/core/error.h"
#include "pml/core/source_manager.h"

#include <format>
#include <iostream>
#include <nlohmann/json.hpp>

namespace pml {

// Error serialisation is owned by pml_api (error_to_dict / error_from_dict);
// the CLI reuses that single model for JSON output and for reconstructing
// printable errors.

// ==========================================================================================================================================================================================================================================═
// Public API
// ==========================================================================================================================================================================================================================================═

void print_error(const PMLException& err)
{
    // format_error_with_source now handles multi-error with context lines
    std::cerr << format_error_with_source(err, get_global_source_manager());
}

/// Convert a structured RenderResult error JSON back to a printable message.
/// Source snippets come from the active runtime's SourceManager (which already
/// cached the executing source).
void print_render_error(const nlohmann::json& err)
{
    PMLException exc = error_from_dict(err);
    std::cerr << format_error_with_source(exc, get_global_source_manager());
}

nlohmann::json error_to_json(const PMLException& e)
{
    return error_to_dict(e);
}

void print_json_error(const PMLException& err)
{
    nlohmann::json j;
    j["success"] = false;
    j["result"] = nullptr;
    j["files"] = nlohmann::json::array();

    if (err.details.empty()) {
        j["error"] = error_to_dict(err);
    } else {
        // Multi-error: produce an error list instead of a single error
        nlohmann::json err_list = nlohmann::json::array();
        for (const auto& sub : err.details) {
            err_list.push_back(error_to_dict(sub));
        }
        j["error"] = nlohmann::json{
            {"type", "MultiError"},
            {"message", std::format("Found {} error(s)", err.details.size())},
            {"details", std::move(err_list)}
        };
    }

    std::cout << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << std::endl;
}

}  // namespace pml
