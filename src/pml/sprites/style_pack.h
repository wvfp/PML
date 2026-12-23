#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Project Style Packs — pml.style/1 tokens, inheritance, overrides and builtins
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Implements the M1 style-token engine from docs/PROJECT_FORMAT.md §2:
//   * StylePack parsing/validation of pml.style/1 JSON
//   * extends chains (built-in bases cel/pixel/flat + project packs), cycles
//   * Dotted token access (`shape.outlineWidth`, `materials.wood.base`, ...)
//   * styleOverrides with constraints.lock enforcement
//   * Projection into the legacy StyleRegistry / PaletteManager
//   * Asset binding + deterministic salted randomness (asset-rand / asset-rand-int)
//   * PML builtins: style-token, palette-role, palette-ramp, style-name,
//     asset-id, asset-seed, asset-rand, asset-rand-int (+ load-style-pack /
//     use-style-pack helpers)
// ==========================================================================================================================================================================================================================================═

#include "environment.h"
#include "pml/core/error.h"
#include "pml/core/types.h"
#include "pml/api/context.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace pml {

struct StyleDescriptor;
class Palette;

// ==========================================================================================================================================================================================================================================═
// Color helpers (shared with style_lint)
// ==========================================================================================================================================================================================================================================═

struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

/// Parse `#RGB`, `#RRGGBB` or `#RRGGBBAA`. Returns nullopt for invalid input.
[[nodiscard]] std::optional<Rgba> parse_style_color(std::string_view hex);

/// Canonical lowercase `#rrggbb` form (alpha dropped). Returns "" if invalid.
[[nodiscard]] std::string canonical_rgb_hex(std::string_view hex);

// ==========================================================================================================================================================================================================================================═
// StyleConstraints — parsed convenience view of `constraints.*`
// ==========================================================================================================================================================================================================================================═

struct StyleConstraints {
    bool palette_only = false;
    std::optional<int> margin;
    std::optional<double> min_contrast;
    std::optional<int> max_colors;
    std::vector<std::string> lock;

    [[nodiscard]] bool is_locked(const std::string& group) const;
};

// ==========================================================================================================================================================================================================================================═
// StylePack — resolved pml.style/1 pack
// ==========================================================================================================================================================================================================================================═

struct StylePack {
    std::string name;
    std::string description;
    std::string version;
    std::vector<std::string> extends; ///< Direct parents (as listed in the pack)
    std::string base;                 ///< Nearest built-in base name (cel/pixel/flat) or ""
    nlohmann::json tokens = nlohmann::json::object(); ///< Resolved token tree
    StyleConstraints constraints;     ///< Parsed view of tokens["constraints"]

    /// Find a leaf/object by dotted path. Returns nullptr when absent.
    [[nodiscard]] const nlohmann::json* find_token(const std::string& path) const;

    /// Look up a token leaf. Unknown/object paths error with `style.token.unknown`.
    [[nodiscard]] Result<nlohmann::json> token(const std::string& path) const;

    /// Semantic palette role (`palette.roles.<role>`).
    [[nodiscard]] Result<std::string> palette_role(const std::string& role) const;

    /// Semantic palette ramp (`palette.ramps.<ramp>`), ordered list of hex colors.
    [[nodiscard]] Result<std::vector<std::string>> palette_ramp(const std::string& ramp) const;

    /// All style colors (palette outline/roles/ramps, light, materials, ui) as
    /// canonical lowercase `#rrggbb`, deduplicated in stable order.
    [[nodiscard]] std::vector<std::string> palette_colors() const;

    [[nodiscard]] bool is_locked(const std::string& group) const {
        return constraints.is_locked(group);
    }

    /// `shape.antiAlias` — false for hard-edged pixel-art packs.
    [[nodiscard]] bool anti_aliased() const;
};

// ==========================================================================================================================================================================================================================================═
// Validation / overrides / projection
// ==========================================================================================================================================================================================================================================═

/// Validate a pml.style/1 JSON object. Returns the token-group subtree
/// (palette/shape/light/detail/materials/ui/constraints) on success.
[[nodiscard]] Result<nlohmann::json> validate_style_pack_json(const nlohmann::json& pack_json,
                                                              const std::string& source = "");

/// Apply dotted-path token overrides (e.g. {"shape.outlineWidth": 3}).
/// Enforces token existence (`style.token.unknown`) and constraints.lock
/// (`style.override.locked`).
[[nodiscard]] Result<StylePack> apply_style_overrides(const StylePack& base,
                                                      const nlohmann::json& overrides);

/// Project a resolved pack onto the legacy StyleDescriptor.
[[nodiscard]] StyleDescriptor style_descriptor_from_pack(const StylePack& pack);

/// Project a resolved pack's palette tokens onto a legacy Palette.
[[nodiscard]] std::shared_ptr<Palette> palette_from_pack(const StylePack& pack);

// ==========================================================================================================================================================================================================================================═
// Active style / asset binding
// ==========================================================================================================================================================================================================================================═

/// Resolve the pack currently bound in PMLContext::current().asset_binding.
/// Errors with `style.pack.missing` when no style is selected.
[[nodiscard]] Result<StylePack> current_style_pack();

/// Select an active style pack (optionally with overrides) without binding a
/// concrete asset. Projects the effective pack into the legacy registries.
[[nodiscard]] Result<void> select_style_pack(
    const std::string& name,
    const nlohmann::json& overrides = nlohmann::json::object());

/// Bind a concrete asset/variant job: resolves style + overrides, stores the
/// effective pack, seed and ids, and projects the style into the legacy
/// registries. `seed` must be >= 0.
[[nodiscard]] Result<void> begin_asset_binding(
    const std::string& asset_id,
    const std::string& variant_id,
    std::int64_t seed,
    const std::string& style_name,
    const nlohmann::json& overrides = nlohmann::json::object(),
    int width = 0, int height = 0);

/// Clear the active binding (does not unload style packs).
void end_asset_binding();

/// The binding stored in the current PMLContext.
[[nodiscard]] const AssetBinding& current_asset_binding();

// ==========================================================================================================================================================================================================================================═
// Deterministic randomness (PROJECT_FORMAT.md §2.4)
// ==========================================================================================================================================================================================================================================═

/// FNV-1a 64-bit over "pml.rand/1\0" + assetId + "\0" + variantId + "\0" +
/// styleName + "\0" + decimal(seed) + "\0" + salt.
[[nodiscard]] std::uint64_t asset_hash64(const AssetBinding& binding, std::string_view salt);

/// (hash64 >> 11) * (1.0 / 9007199254740992.0) — double in [0, 1).
[[nodiscard]] double asset_rand_for(const AssetBinding& binding, std::string_view salt);

/// hash64 % n — integer in [0, n); requires n > 0.
[[nodiscard]] std::int64_t asset_rand_int_for(const AssetBinding& binding,
                                              std::string_view salt,
                                              std::int64_t n);

/// Convenience wrappers using current_asset_binding().
[[nodiscard]] double asset_rand(std::string_view salt);
[[nodiscard]] std::int64_t asset_rand_int(std::string_view salt, std::int64_t n);

// ==========================================================================================================================================================================================================================================═
// Builtin registration
// ==========================================================================================================================================================================================================================================═

/// Register style-token / palette-role / palette-ramp / style-name / asset-id /
/// asset-seed / asset-rand / asset-rand-int (+ load-style-pack / use-style-pack).
void register_style_tokens(std::shared_ptr<Environment> env);

} // namespace pml