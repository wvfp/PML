#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Style Lint — basic style checks for M1
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Implements the M1 "基础风格 lint":
//   * off-palette colors in rendered pixels (`style.check.palette`)
//   * maxColors overflow (`style.check.max-colors`)
//   * hardcoded color literals in PML source (`style.check.hardcoded-color`)
// Diagnostics use the unified shape from docs/PROJECT_FORMAT.md §6.2:
// severity, code, rule, message, hint (+ optional color/count/line/column).
// ==========================================================================================================================================================================================================================================═

#include "style_pack.h"

#include <cstdint>
#include <string>
#include <vector>

namespace pml {

struct StyleLintIssue {
    std::string severity; ///< "error" | "warning" | "info"
    std::string code;     ///< e.g. "style.check.palette"
    std::string rule;     ///< e.g. "paletteOnly"
    std::string message;
    std::string hint;
    std::string color;    ///< Offending color (canonical #rrggbb) when applicable
    int count = 0;        ///< Number of pixels (image lint) or 1 (source lint)
    int line = 0;         ///< 1-based line (source lint)
    int column = 0;       ///< 1-based column (source lint)
};

/// Check RGBA8 pixels (row-major, 4 bytes per pixel) against a resolved style.
///
/// Rules:
///   * `constraints.paletteOnly`: pixels with alpha >= 16 must use colors from
///     the style palette set. Opaque off-palette pixels are errors; when
///     `shape.antiAlias` is on, semi-transparent off-palette pixels are
///     reported as warnings (anti-alias bleed).
///   * `constraints.maxColors`: distinct fully-opaque colors may not exceed the
///     limit (error).
[[nodiscard]] std::vector<StyleLintIssue> lint_image_pixels(const StylePack& style,
                                                            const std::uint8_t* rgba,
                                                            int width,
                                                            int height);

/// Scan PML source text for raw hex color literals (#RGB / #RRGGBB /
/// #RRGGBBAA). Comments (`;` to end of line) are ignored. Every literal yields
/// a `style.check.hardcoded-color` warning suggesting style tokens instead.
[[nodiscard]] std::vector<StyleLintIssue> lint_source_colors(const std::string& source,
                                                             const StylePack& style,
                                                             const std::string& filename = "");

} // namespace pml