#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Style Engine — StyleDescriptor + StyleRegistry + Builtins
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Ported from pml/sprites/style.py. Three predefined named styles:
//   "cel"   – thick outlines, cel shading, highlights
//   "pixel" – pixel art style, no anti-alias, larger pixel size
//   "flat"  – no outlines, flat shading, no highlights
// ==========================================================================================================================================================================================================================================═

#include "environment.h"
#include "types.h"
#include "pml/api/context.h"
#include "style_pack.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// StyleDescriptor — Visual Style Parameters
// ==========================================================================================================================================================================================================================================═

/// Data-only struct holding visual style parameters that propagate to
/// child sprite components.  Matches Python StyleDescriptor exactly.
struct StyleDescriptor {
    float outline_width = 2.0f;
    std::string outline_color = "#000000";
    std::string outline_style = "solid";
    std::string shading = "flat";
    bool shadow = false;
    bool highlight = true;
    int pixel_size = 1;
    bool anti_alias = true;
    float corner_radius = 0.0f;

    // ---- Rough-style fields (optional, 0 = off) ----------------------------------------─
    float roughness = 0.0f;
    float bowing = 1.0f;
    int seed = 0;
    std::string fill_style = "solid";  // "solid", "hachure", "cross-hatch", "zigzag", "dots", "dashed"

    /// Convert all fields to a flat keyword-argument map for graphic primitives.
    /// Keys are hyphenated (e.g. "outline-width") matching PML keyword convention.
    [[nodiscard]] std::unordered_map<std::string, Value> to_kwargs() const;

    /// Return a new StyleDescriptor with fields overridden by the kwargs map.
    /// Only keys present in the map are changed; all others keep their current value.
    [[nodiscard]] StyleDescriptor
    merge(const std::unordered_map<std::string, Value>& overrides) const;

    /// Return a new StyleDescriptor with fields overridden by another descriptor.
    /// All non-nil fields in `overrides` replace the corresponding field.
    [[nodiscard]] StyleDescriptor merge(const StyleDescriptor& overrides) const;
};

// ==========================================================================================================================================================================================================================================═
// StyleRegistry — Global Named Style Registry (Singleton)
// ==========================================================================================================================================================================================================================================═

/// Registry of named styles.  Pre-populated with "cel", "pixel", and "flat".
/// User-defined styles are added via `define-style` at the PML level.
///
/// The global accessor `instance()` delegates to the current PMLContext so
/// that style state is scoped per PMLRuntime instance.
class StyleRegistry {
  public:
    StyleRegistry();

    /// Return the registry attached to the current runtime context,
    /// lazily creating it if necessary.
    [[nodiscard]] static StyleRegistry& instance();

    /// Define or override a named style (legacy `define-style`).
    void define(const std::string& name, const StyleDescriptor& style);

    /// Retrieve a named style.  Project style packs (pml.style/1) are projected
    /// to a StyleDescriptor on demand.  Falls back to "cel" if not found.
    StyleDescriptor get(const std::string& name) const;

    /// Check whether a name is registered (legacy style or loaded style pack).
    bool has(const std::string& name) const;

    // ---- Project style packs (pml.style/1) ------------------------------------------------

    /// Validate and register a style pack. The name is reserved: built-in
    /// base names (cel/pixel/flat) are rejected. Later definitions win.
    /// Returns the pack name.
    [[nodiscard]] Result<std::string> define_style_pack(const nlohmann::json& pack_json,
                                                        const std::string& source = "");

    /// Load and register a pml.style/1 JSON file. Returns the pack name.
    [[nodiscard]] Result<std::string> load_style_pack_file(const std::string& path);

    /// Check whether a named pack (or built-in base) is available.
    [[nodiscard]] bool has_style_pack(const std::string& name) const;

    /// Resolve a pack (or built-in base) with `extends` applied. Results are
    /// cached until the next define/load.
    [[nodiscard]] Result<StylePack> resolve_style_pack(const std::string& name) const;

    /// Resolve a pack and apply dotted-path styleOverrides.
    [[nodiscard]] Result<StylePack> effective_style_pack(
        const std::string& name,
        const nlohmann::json& overrides = nlohmann::json::object()) const;

    /// Names of all registered project packs (sorted).
    [[nodiscard]] std::vector<std::string> style_pack_names() const;

    /// True for the built-in base names (`cel`, `pixel`, `flat`).
    [[nodiscard]] static bool is_builtin_style_name(const std::string& name);

    /// Built-in base token tree for `cel`/`pixel`/`flat` (static, never fails).
    [[nodiscard]] static const nlohmann::json& builtin_style_tokens(const std::string& name);

    /// Project a resolved pack's descriptor into the legacy style table,
    /// replacing any previous projection of the same name.
    void project_style(const StylePack& pack);

  private:
    std::unordered_map<std::string, StyleDescriptor> m_styles;
    std::map<std::string, nlohmann::json> m_packs; ///< Validated raw pack JSON by name
    mutable std::unordered_map<std::string, StylePack> m_resolved; ///< Resolution cache
    std::set<std::string> m_projected; ///< Names whose m_styles entry came from a pack
};

// ==========================================================================================================================================================================================================================================═
// Free functions
// ==========================================================================================================================================================================================================================================═

/// Resolve a style value (Symbol, string, or shared_ptr<StyleDescriptor>)
/// to a concrete StyleDescriptor.  Falls back to "cel" on unknown names.
StyleDescriptor resolve_style(const Value& style_val);

/// Register `define-style` and `use-style` builtins into the given environment.
void register_style(std::shared_ptr<Environment> env);

} // namespace pml
