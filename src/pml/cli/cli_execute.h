#pragma once

// ==========================================================================================================================================================================================================================================═
// PML CLI — Execution mode entry points
//
// File execution, JSON output, and REPL modes.
// ==========================================================================================================================================================================================================================================═

struct CLIOptions;
namespace pml { class PMLRuntime; }

namespace pml {

/// Execute a PML file, optionally auto-rendering compositions to disk.
int run_file_mode(const CLIOptions& opts, PMLRuntime& runtime);

/// Execute a PML file and output results as JSON.
int run_json_mode(const CLIOptions& opts, PMLRuntime& runtime);

/// Execute a PML file and emit an editor-protocol (pml.editor/1) JSON document.
int run_scene_mode(const CLIOptions& opts, PMLRuntime& runtime);

/// Validate a PML file without executing — reports all errors found.
int run_check_mode(const CLIOptions& opts, PMLRuntime& runtime);

/// Run the interactive REPL.
int run_repl_mode(PMLRuntime& runtime);

}  // namespace pml
