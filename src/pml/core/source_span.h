#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Source Span — compact source range attached to runtime artifacts
// ==========================================================================================================================================================================================================================================═
//
// A SourceSpan stores a 1-based, half-open range [start, end) in a source
// file identified by a per-runtime file id (registered through SourceManager).
// It is intentionally small and trivially copyable so it can be embedded in
// scene-graph nodes without owning a filename string per object.
// ==========================================================================================================================================================================================================================================═

#include <cstdint>

namespace pml {

struct SourceSpan {
    std::uint32_t file_id{0};     ///< 0 = unknown / no source information
    std::int32_t start_line{0};   ///< 1-based start line
    std::int32_t start_column{0}; ///< 1-based start column
    std::int32_t end_line{0};     ///< 1-based exclusive end line
    std::int32_t end_column{0};   ///< 1-based exclusive end column

    [[nodiscard]] constexpr bool valid() const noexcept {
        return file_id != 0 && start_line > 0;
    }
};

}  // namespace pml
