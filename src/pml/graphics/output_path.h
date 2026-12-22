#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Output Path Resolution — shared policy for render builtins and CLI -o
//
// Rules:
//   - Absolute output filenames are used as-is (lexically normalised).
//   - Relative filenames with an active output directory (-o) are placed
//     under that directory preserving subdirectories; paths escaping the
//     output directory via ".." are rejected.
//   - Relative filenames without -o resolve against the current source file's
//     directory (or the working directory when there is no source file).
//   - All resolved paths are absolute and lexically normalised.
// ==========================================================================================================================================================================================================================================═

#include "pml/core/error.h"

#include <string>

namespace pml {

/// Convert @p path to an absolute, lexically normalised path string.
/// Relative paths resolve against the current working directory.
[[nodiscard]] std::string absolute_path(const std::string& path);

/// Resolve an output filename according to the active PMLContext.
/// Does not create directories.
[[nodiscard]] Result<std::string> resolve_output_path(const std::string& filename);

/// Resolve an output filename and ensure its parent directory exists.
[[nodiscard]] Result<std::string> prepare_output_path(const std::string& filename);

}  // namespace pml
