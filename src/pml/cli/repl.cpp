// ==========================================================================================================================================================================================================================================═
// PML REPL — Interactive Read-Eval-Print Loop Implementation
//
// Ported from pml/repl.py.  Provides line-by-line interactive evaluation
// with multi-line expression support and structured error display.
//
// Unlike file/JSON execution modes, the REPL evaluates each line through
// PMLRuntime::execute() to ensure consistent context (arena, call stack,
// canvas/timeline state) with the other modes.
// ==========================================================================================================================================================================================================================================═

#include "repl.h"

#include "pml/api/api.h"
#include "pml/core/error.h"
#include "pml/core/source_manager.h"
#include "pml/core/types.h"
#include "pml/core/version.h"

#include <cstdio>
#include <iostream>
#include <string>

namespace pml {

// Forward declaration (defined below)
static std::string format_error(const PMLException& err);

// ==========================================================================================================================================================================================================================================═
// LineAccumulator — multi-line expression support
// ==========================================================================================================================================================================================================================================═

LineAccumulator::LineAccumulator() = default;

void LineAccumulator::update_depth(const std::string& line)
{
    bool in_string = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') {
            in_string = !in_string;
        } else if (!in_string) {
            if (c == '(') {
                ++m_depth;
            } else if (c == ')') {
                if (m_depth > 0) --m_depth;
            }
        }
    }
}

bool LineAccumulator::add_line(const std::string& line)
{
    if (!m_source.empty()) {
        m_source += '\n';
    }
    m_source += line;
    update_depth(line);
    // Expression is complete when parens are balanced and we have content
    return m_depth == 0 && !m_source.empty();
}

void LineAccumulator::reset()
{
    m_source.clear();
    m_depth = 0;
}

// ==========================================================================================================================================================================================================================================═
// REPL line evaluation
// ==========================================================================================================================================================================================================================================═

bool run_repl_line(const std::string& line, PMLRuntime& runtime)
{
    // Trim whitespace
    std::string trimmed = line;
    trimmed.erase(0, trimmed.find_first_not_of(" \t\n\r"));
    trimmed.erase(trimmed.find_last_not_of(" \t\n\r") + 1);

    if (trimmed.empty()) {
        return true;  // skip blank lines
    }

    // Check for exit commands
    if (trimmed == "(exit)" || trimmed == "exit" || trimmed == "quit") {
        return false;
    }

    try {
        // Evaluate through PMLRuntime::execute_interactive(): it activates the
        // runtime context/arena, caches "<stdin>" in the context's own
        // SourceManager (used by the error callback below), sets
        // __source_file__, prints each expression value, and continues after
        // recoverable evaluation errors.
        runtime.execute_interactive(
            trimmed, "<stdin>",
            [](const Value& value) {
                if (!is_nil(value)) {
                    std::cout << value_to_string(value) << std::endl;
                }
            },
            [](const PMLException& err) {
                std::cerr << format_error(err) << std::endl;
            });
    } catch (const std::exception& e) {
        std::cerr << "Internal error: " << e.what() << std::endl;
    }

    return true;
}

// ==========================================================================================================================================================================================================================================═
// Main REPL loop
// ==========================================================================================================================================================================================================================================═

void run_repl(PMLRuntime& runtime)
{
    std::cout << "PML " << pml::kVersion << " — Type (exit) or Ctrl-D to quit." << std::endl;

    LineAccumulator accumulator;
    std::string line;

    while (true) {
        // Show prompt based on accumulator state
        if (accumulator.is_active()) {
            std::cout << "     ";  // continuation prompt
        } else {
            std::cout << "pml> ";
        }
        std::cout.flush();

        // Read a line
        if (!std::getline(std::cin, line)) {
            // EOF or error
            if (std::cin.eof()) {
                std::cout << std::endl;
            }
            break;
        }

        // Add to accumulator
        bool complete = accumulator.add_line(line);

        if (!complete) {
            continue;  // need more lines
        }

        // Execute the accumulated expression via PMLRuntime
        const auto source = accumulator.source();
        accumulator.reset();

        if (!run_repl_line(source, runtime)) {
            break;  // exit command
        }
    }
}

// ==========================================================================================================================================================================================================================================═
// Error formatting helper
// ==========================================================================================================================================================================================================================================═

static std::string format_error(const PMLException& err)
{
    // Snippets come from the active runtime context's SourceManager (loaded by
    // PMLRuntime::execute_interactive() before evaluation).
    return format_error_with_source(err, get_global_source_manager());
}

}  // namespace pml