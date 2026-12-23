// ==========================================================================================================================================================================================================================================═
// PML Style Lint — implementation
// ==========================================================================================================================================================================================================================================═

#include "style_lint.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <set>

namespace pml {

namespace {

constexpr std::uint8_t kMinAlpha = 16;

std::uint32_t rgb_key(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return (static_cast<std::uint32_t>(r) << 16) | (static_cast<std::uint32_t>(g) << 8) |
           static_cast<std::uint32_t>(b);
}

std::string hex_from_key(std::uint32_t key) {
    return std::format("#{:06x}", key);
}

bool style_anti_aliased(const StylePack& style) {
    return style.anti_aliased();
}

/// True when `color` lies (within `tol` per channel) on the straight line between
/// two palette colours — i.e. it is an anti-alias / alpha blend artefact rather
/// than a deliberately introduced off-palette colour.
bool is_blend_of_palette(const std::vector<std::array<std::uint8_t, 3>>& palette,
                         const std::uint8_t* px, int tol) {
    constexpr int kSteps = 24;
    for (std::size_t i = 0; i < palette.size(); ++i) {
        for (std::size_t j = i; j < palette.size(); ++j) {
            const auto& a = palette[i];
            const auto& b = palette[j];
            for (int s = 0; s <= kSteps; ++s) {
                const double t = static_cast<double>(s) / kSteps;
                const int r = static_cast<int>(std::lround(a[0] * t + b[0] * (1.0 - t)));
                const int g = static_cast<int>(std::lround(a[1] * t + b[1] * (1.0 - t)));
                const int bl = static_cast<int>(std::lround(a[2] * t + b[2] * (1.0 - t)));
                if (std::abs(r - px[0]) <= tol && std::abs(g - px[1]) <= tol &&
                    std::abs(bl - px[2]) <= tol)
                    return true;
            }
        }
    }
    return false;
}

} // namespace

std::vector<StyleLintIssue> lint_image_pixels(const StylePack& style, const std::uint8_t* rgba,
                                              int width, int height) {
    std::vector<StyleLintIssue> issues;
    if (!rgba || width <= 0 || height <= 0)
        return issues;

    const bool palette_only = style.constraints.palette_only;
    const bool anti_alias = style_anti_aliased(style);
    const std::size_t pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    if (palette_only) {
        std::set<std::uint32_t> palette_set;
        std::vector<std::array<std::uint8_t, 3>> palette_rgb;
        for (const auto& color : style.palette_colors()) {
            if (auto parsed = parse_style_color(color)) {
                if (palette_set.insert(rgb_key(parsed->r, parsed->g, parsed->b)).second)
                    palette_rgb.push_back({parsed->r, parsed->g, parsed->b});
            }
        }

        struct OffPaletteInfo {
            int count = 0;
            bool any_opaque = false;
        };
        std::map<std::uint32_t, OffPaletteInfo> offending;

        for (std::size_t i = 0; i < pixel_count; ++i) {
            const std::uint8_t* px = rgba + i * 4;
            const std::uint8_t a = px[3];
            if (a < kMinAlpha)
                continue;
            const std::uint32_t key = rgb_key(px[0], px[1], px[2]);
            if (palette_set.find(key) != palette_set.end())
                continue;
            auto& info = offending[key];
            info.count += 1;
            if (a == 255)
                info.any_opaque = true;
        }

        for (const auto& [key, info] : offending) {
            const std::string hex = hex_from_key(key);
            // Anti-aliased rendering blends neighbouring palette colours along
            // every edge; those blends are reported as a single soft warning
            // instead of hard palette violations.
            const std::uint8_t rgb[3] = {static_cast<std::uint8_t>((key >> 16) & 0xFF),
                                         static_cast<std::uint8_t>((key >> 8) & 0xFF),
                                         static_cast<std::uint8_t>(key & 0xFF)};
            const bool soft = anti_alias && (!info.any_opaque || is_blend_of_palette(palette_rgb, rgb, 8));
            StyleLintIssue issue;
            issue.severity = soft ? "warning" : "error";
            issue.code = "style.check.palette";
            issue.rule = "paletteOnly";
            issue.color = hex;
            issue.count = info.count;
            issue.message = soft
                ? std::format("off-palette anti-alias blend {} ({} pixel{}) outside style '{}' palette",
                              hex, info.count, info.count == 1 ? "" : "s", style.name)
                : std::format("off-palette color {} ({} pixel{}) is not in style '{}' palette", hex,
                              info.count, info.count == 1 ? "" : "s", style.name);
            issue.hint = soft
                ? "Blend against palette colors only, or add the blended color to the style palette if it is intentional"
                : "Use (palette-role ...), (palette-ramp ...) or (style-token ...) colors, or add the color to the style pack";
            issues.push_back(std::move(issue));
        }
    }

    if (style.constraints.max_colors && *style.constraints.max_colors > 0) {
        std::set<std::uint32_t> opaque_colors;
        std::vector<std::array<std::uint8_t, 3>> palette_rgb;
        std::set<std::uint32_t> palette_keys;
        for (const auto& color : style.palette_colors()) {
            if (auto parsed = parse_style_color(color)) {
                const auto key = rgb_key(parsed->r, parsed->g, parsed->b);
                if (palette_keys.insert(key).second)
                    palette_rgb.push_back({parsed->r, parsed->g, parsed->b});
            }
        }
        for (std::size_t i = 0; i < pixel_count; ++i) {
            const std::uint8_t* px = rgba + i * 4;
            if (px[3] != 255)
                continue;
            const std::uint32_t key = rgb_key(px[0], px[1], px[2]);
            if (palette_keys.count(key)) {
                opaque_colors.insert(key);
                continue;
            }
            // Anti-aliased seams mix neighbouring palette colors into opaque
            // pixels that are not themselves palette entries; those blends do
            // not count against the palette budget.
            if (anti_alias && is_blend_of_palette(palette_rgb, px, 10))
                continue;
            opaque_colors.insert(key);
        }
        if (static_cast<int>(opaque_colors.size()) > *style.constraints.max_colors) {
            StyleLintIssue issue;
            issue.severity = "error";
            issue.code = "style.check.max-colors";
            issue.rule = "maxColors";
            issue.count = static_cast<int>(opaque_colors.size());
            issue.message = std::format(
                "asset uses {} distinct opaque colors, exceeding style '{}' maxColors {}",
                opaque_colors.size(), style.name, *style.constraints.max_colors);
            issue.hint = "Merge similar shades onto palette ramp stops or adjust constraints.maxColors";
            issues.push_back(std::move(issue));
        }
    }

    return issues;
}

std::vector<StyleLintIssue> lint_source_colors(const std::string& source, const StylePack& style,
                                               const std::string& filename) {
    std::vector<StyleLintIssue> issues;
    int line = 1;
    int column = 1;
    bool in_string = false;
    bool in_comment = false;

    const auto is_hex = [](unsigned char c) { return std::isxdigit(c) != 0; };
    const auto is_ident_char = [](unsigned char c) {
        return std::isalnum(c) != 0 || c == '_' || c == '-';
    };

    const std::size_t n = source.size();
    std::size_t i = 0;
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(source[i]);

        if (c == '\n') {
            ++line;
            column = 1;
            in_comment = false;
            ++i;
            continue;
        }

        if (!in_string && c == ';') {
            in_comment = true;
            ++column;
            ++i;
            continue;
        }

        if (in_comment) {
            ++column;
            ++i;
            continue;
        }

        if (in_string && c == '\\' && i + 1 < n) {
            // Skip the escaped character.
            column += 2;
            i += 2;
            continue;
        }

        if (c == '"') {
            in_string = !in_string;
            ++column;
            ++i;
            continue;
        }

        if (c == '#') {
            std::size_t j = i + 1;
            while (j < n && is_hex(static_cast<unsigned char>(source[j])) &&
                   j - i - 1 < 16) {
                ++j;
            }
            const std::size_t run = j - (i + 1);
            const bool boundary_ok =
                (j >= n) || !is_ident_char(static_cast<unsigned char>(source[j]));
            if (boundary_ok && (run == 3 || run == 6 || run == 8)) {
                const std::string literal = source.substr(i, run + 1);
                const std::string canonical = canonical_rgb_hex(literal);
                StyleLintIssue issue;
                issue.severity = "warning";
                issue.code = "style.check.hardcoded-color";
                issue.rule = "hardcoded-color";
                issue.color = canonical.empty() ? literal : canonical;
                issue.count = 1;
                issue.line = line;
                issue.column = column;
                issue.message = filename.empty()
                    ? std::format("hardcoded color literal {} in source", literal)
                    : std::format("hardcoded color literal {} in {}:{}:{}", literal, filename, line,
                                  column);
                issue.hint = std::format(
                    "Use style tokens instead of raw colors: (palette-role \"...\"), (palette-ramp \"...\") "
                    "or (style-token \"...\") (style '{}')",
                    style.name);
                issues.push_back(std::move(issue));
                // Advance over the literal.
                column += static_cast<int>(run + 1);
                i = j;
                continue;
            }
        }

        ++column;
        ++i;
    }

    return issues;
}

} // namespace pml