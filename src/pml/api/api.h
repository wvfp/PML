#pragma once

// ==========================================================================================================================================================================================================================================═
// PML API — PMLRuntime facade for LLM agents.
//
// Ported from pml/api.py.  Wraps the full interpreter pipeline
// (lex → parse → expand → evaluate) and provides structured error
// feedback with repair hints.
// ==========================================================================================================================================================================================================================================═

#include "pml/core/error.h"
#include "pml/core/types.h"
#include "pml/api/context.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// ValidationResult — structured result of validating PML source code.
// ==========================================================================================================================================================================================================================================═

/// Result of validating PML source (lex + parse + expand, no evaluation).
struct ValidationResult {
    bool valid{true};
    std::vector<nlohmann::json> errors;
    std::vector<nlohmann::json> warnings;
};

// ==========================================================================================================================================================================================================================================═
// RenderResult — structured result of executing PML source code.
// ==========================================================================================================================================================================================================================================═

/// Result of executing PML source code, matching Python's RenderResult dataclass.
struct RenderResult {
    bool success{false};
    nlohmann::json value;                ///< Serialized return value (JSON).
    std::vector<std::string> files;      ///< Output files produced (e.g. rendered images).
    std::optional<nlohmann::json> error; ///< Error dict if success is false.

    /// Serialise to a JSON object matching Python's RenderResult.to_dict().
    [[nodiscard]] nlohmann::json to_json() const;
};

/// Result of executing PML source and keeping the raw last Value (project
/// templates need GraphicObject / Composition / HashMap values, which the
/// JSON RenderResult cannot carry).
struct RawExecutionResult {
    bool success{false};
    Value value;
    nlohmann::json error;   ///< Serialized error dict (null when success)
    std::vector<std::string> files;
};

// ==========================================================================================================================================================================================================================================═
// PMLRuntime — high-level API wrapping the full interpreter pipeline.
// ==========================================================================================================================================================================================================================================═

/// High-level API for LLM agents to interact with PML.
///
/// Wraps the full interpreter pipeline (lex → parse → expand → evaluate)
/// and provides structured execution with persistent environment across calls.
///
/// Threading contract:
///   * A single PMLRuntime instance is NOT internally synchronized. Do not call
///     execute(), execute_interactive(), validate(), reset(), or execute_file()
///     on the same instance concurrently from multiple threads.
///   * Separate PMLRuntime instances may be evaluated concurrently on different
///     threads for in-memory evaluation: the active context, arena, call stack,
///     and source cache are thread-local. Process-wide facilities such as
///     BackendRegistry's active render backend (and the Skia GPU backend) are
///     still shared and may only be used from one thread at a time.
///
/// Usage::
///   PMLRuntime rt;
///   auto result = rt.execute("(+ 1 2)");
///   assert(result.success && result.value == 3);
class PMLRuntime {
  public:
    /// Construct the runtime, creating a global environment and registering
    /// all builtins, graphics, sprites, animation, and skeleton procedures.
    PMLRuntime();

    /// Reset the runtime to a fresh state.
    ///
    /// Recreates the global environment and context, re-registering all
    /// builtins.  All user definitions, canvas state, styles, palettes,
    /// and compositions are discarded.
    void reset();

    /// Execute a PML source string.
    ///
    /// The environment persists across calls — definitions from a previous
    /// execute() are visible in the next.
    ///
    /// @param source   PML source code.
    /// @param filename Optional filename for error reporting (default "<stdin>").
    /// @return A RenderResult with the serialised last value (or error).
    [[nodiscard]] RenderResult execute(const std::string& source,
                                       const std::string& filename = "<stdin>");

    /// Execute PML source and return the raw last value together with the
    /// serialized error (if any). Used by the project/template builder.
    [[nodiscard]] RawExecutionResult
    evaluate_raw(const std::string& source,
                 const std::string& filename = "<stdin>");

    /// Execute PML interactively (REPL mode).
    ///
    /// Uses the same pipeline and state setup as execute(): activates the
    /// runtime context, resets the call stack, activates the arena, records the
    /// source for error snippets, and sets __source_file__.  Unlike execute():
    ///   * @p on_value is invoked for every top-level expression value;
    ///   * lex/parse/expand errors are delivered to @p on_error and stop;
    ///   * evaluation errors are delivered to @p on_error and evaluation
    ///     continues with the next expression.
    void execute_interactive(const std::string& source,
                             const std::string& filename,
                             const std::function<void(const Value&)>& on_value,
                             const std::function<void(const PMLException&)>& on_error);

    /// Execute a PML file.
    ///
    /// Convenience wrapper: reads the file and calls execute() with the
    /// filename set to the file path.
    ///
    /// @param path  Path to the .pml file.
    /// @return A RenderResult.
    [[nodiscard]] RenderResult execute_file(const std::string& path);

    /// Execute PML source and return a JSON structure.
    ///
    /// This is the LLM-friendly entry point — the result is a JSON object
    /// matching the Python API's RenderResult.to_dict() exactly.
    ///
    /// @param source  PML source code.
    /// @param options Optional map with keys like "filename".
    /// @return JSON object with "success", "value", "files", "error" keys.
    [[nodiscard]] nlohmann::json
    execute_pml(const std::string& source,
                const nlohmann::json& options = nlohmann::json::object());

    /// Execute PML and return an editor-protocol envelope (pml.editor/1).
    ///
    /// The envelope contains the usual execution fields (success/value/files/
    /// error) plus `diagnostics`, and scene snapshots (`scene`, `compositions`,
    /// `timeline`). Options: "filename" (string), "include_scene" (bool).
    [[nodiscard]] nlohmann::json
    execute_document(const std::string& source,
                     const nlohmann::json& options = nlohmann::json::object());

    /// Validate PML source code without executing it.
    ///
    /// Checks lexing, parsing, and macro expansion for errors.
    /// Does NOT evaluate — safe for untrusted or incomplete code.
    ///
    /// @param source   PML source code.
    /// @param filename Optional filename for error reporting.
    /// @return A ValidationResult with errors (if any).
    [[nodiscard]] ValidationResult
    validate(const std::string& source,
             const std::string& filename = "<validate>");

    /// Access the underlying global environment (for advanced use/testing).
    [[nodiscard]] std::shared_ptr<Environment> env() const noexcept;

    /// Access the per-runtime arena for short-lived allocations.
    [[nodiscard]] Arena& arena() noexcept {
        return m_arena;
    }

    /// Access the runtime context (canvas, timeline, styles, palettes, compositions).
    [[nodiscard]] PMLContext& context() noexcept {
        return ctx_;
    }

    /// Read-only access to registered compositions.
    [[nodiscard]] const std::vector<std::shared_ptr<Composition>>& compositions() const noexcept {
        return ctx_.registered_compositions();
    }

  private:
    std::shared_ptr<Environment> m_env;
    Arena m_arena;   ///< per-runtime arena for short-lived AST/eval temporaries
    PMLContext ctx_; ///< per-runtime mutable global state (replaces singletons)

    /// Create and populate the global environment with all builtins.
    void init_global_env();

    /// Shared implementation for execute() and execute_interactive().
    /// @p on_value/@p on_error may be null. When @p continue_on_error is true,
    /// evaluation errors are reported via on_error and skipped.
    [[nodiscard]] RenderResult execute_impl(
        const std::string& source, const std::string& filename,
        const std::function<void(const Value&)>* on_value,
        const std::function<void(const PMLException&)>* on_error,
        bool continue_on_error, Value* raw_out = nullptr);
};

// ==========================================================================================================================================================================================================================================═
// Value serialisation helpers
// ==========================================================================================================================================================================================================================================═

/// Convert a PML runtime Value to a JSON-serialisable type.
/// Matches Python's _serialize_value() exactly.
[[nodiscard]] nlohmann::json serialize_value(const Value& val);

/// Convert a PMLException to a structured error dict with repair hints.
/// Matches Python's _error_to_dict() exactly.
[[nodiscard]] nlohmann::json error_to_dict(const PMLException& e);

/// Reconstruct a PMLException from its structured error dict.
///
/// Accepts both the flat location fields produced by error_to_dict()
/// (`line`, `column`, `end_line`, `end_column`, `filename`) and the legacy
/// nested `location` object, and recursively restores `call_stack` and
/// `details`. Unknown error type names fall back to GeneralError.
[[nodiscard]] PMLException error_from_dict(const nlohmann::json& j);

/// Generate an LLM-friendly repair hint based on error code.
[[nodiscard]] std::string generate_hint(ErrorCode code);

} // namespace pml
