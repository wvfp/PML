#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Runtime Context — Aggregates per-runtime mutable global state
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Replaces the loose global singletons (_current_canvas, g_timeline,
// StyleRegistry::instance(), PaletteManager::instance()) with an explicit
// context object owned by PMLRuntime.
//
// Design notes:
//   * Each PMLRuntime instance owns one PMLContext.
//   * A thread-local pointer selects the "current" context; singleton-style
//     accessors in graphics/animation/sprites delegate to PMLContext::current().
//   * When no runtime has been activated on the current thread, current()
//     falls back to an explicit per-thread fallback context (fallback()),
//     preserving compatibility for accessors used outside PMLRuntime::execute()
//     (e.g. standalone unit tests) without sharing mutable state across threads.
// ==========================================================================================================================================================================================================================================═

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pml {

// Forward declarations keep the header lightweight and avoid circular
// include dependencies between core/graphics/animation/sprites.
class AssetCache;
struct StylePack;
class CallStack;
class Camera3D;
class Canvas;
class ComponentRegistry;
class Composition;
class ModuleLoader;
class NameRegistry;
class SourceManager;
class Timeline;
class StyleRegistry;
class PaletteManager;
class TilemapManager;
class TilesetManager;
class TextureCache;

/// Active project style / asset binding used by the style-token builtins
/// (`style-token`, `palette-role`, `palette-ramp`, `style-name`, `asset-id`,
/// `asset-seed`, `asset-rand`, `asset-rand-int`) and by the deterministic
/// per-asset random stream.
struct AssetBinding {
    bool active = false;                          ///< True while building a concrete asset/variant job
    std::string style_name;                       ///< Effective style pack name (empty = none selected)
    std::string asset_id;                         ///< Manifest asset id (e.g. "icons/potion")
    std::string variant_id;                       ///< Variant id ("" for the implicit single variant)
    std::int64_t seed = 1;                        ///< Effective integer seed
    int width = 0;                                ///< Resolved output width (0 = unspecified)
    int height = 0;                               ///< Resolved output height (0 = unspecified)
    std::shared_ptr<const StylePack> effective_pack; ///< Resolved pack with styleOverrides applied

    /// Asset id with variant suffix where applicable (e.g. "icons/potion__red").
    [[nodiscard]] std::string display_id() const {
        return variant_id.empty() ? asset_id : asset_id + "__" + variant_id;
    }
};

/// Runtime context that holds all per-instance mutable global state.
class PMLContext {
  public:
    PMLContext();
    ~PMLContext();

    PMLContext(const PMLContext&) = delete;
    PMLContext& operator=(const PMLContext&) = delete;

    // ---- Subsystem state ------------------------------------------------------------------------------------------------─

    std::shared_ptr<Canvas> current_canvas;   ///< Active canvas set by (canvas ...)
    std::shared_ptr<Timeline> timeline;       ///< Active animation timeline
    std::unique_ptr<StyleRegistry> styles;    ///< Named style registry
    std::unique_ptr<PaletteManager> palettes; ///< Named palette registry + active palette
    std::unique_ptr<ComponentRegistry> component_registry; ///< Sprite component registry
    std::unique_ptr<TilemapManager> tilemaps; ///< Named tilemap registry
    std::unique_ptr<TilesetManager> tilesets; ///< Named tileset registry
    std::unique_ptr<AssetCache> assets;       ///< Loaded image asset cache
    std::unique_ptr<class TextureCache> texture_cache; ///< Baked texture LRU cache

    // ---- Name registry ----------------------------------------------------------------------------------
    std::unique_ptr<NameRegistry> name_registry; ///< Named object registry (F9)

    // ---- Per-runtime call stack & source cache --------------------------------------------------
    /// Call stack for error reporting (pushed/popped during function application).
    std::unique_ptr<CallStack> call_stack;
    /// Source file cache for error snippet display.
    std::unique_ptr<SourceManager> source_manager;

    // ---- Per-runtime 3D camera & module loader --------------------------------------------------
    std::unique_ptr<class Camera3D> camera;       ///< 3D camera state (perspective/orthographic)
    std::shared_ptr<ModuleLoader> module_loader;  ///< Module loading with caching

    // ---- Macro expansion state ------------------------------------------------------------------
    int macro_depth = 0; ///< Macro expansion recursion depth (reset per execute())

    std::vector<std::shared_ptr<Composition>> compositions; ///< Registered compositions
    std::vector<std::string> output_files;                  ///< Paths written by this runtime
    std::vector<std::string> rendered_compositions;         ///< Composition names rendered this run

    /// Active project style / asset binding (see AssetBinding).
    AssetBinding asset_binding;

    std::string source_dir; ///< Directory of the currently executing PML file (for relative paths)
    std::string output_dir; ///< CLI -o output directory override (empty = none)

    // ---- Lifecycle ------------------------------------------------------------------------------------------------------------─

    /// Reset all state to a fresh runtime state (predefined styles/palettes
    /// are re-registered).
    void reset();

    /// Read-only access to registered compositions.
    [[nodiscard]] const std::vector<std::shared_ptr<Composition>>& registered_compositions() const noexcept {
        return compositions;
    }

    /// Read-only access to output file paths.
    [[nodiscard]] const std::vector<std::string>& output_paths() const noexcept {
        return output_files;
    }

    // ---- Current-context access ------------------------------------------------------------------------------------

    /// Return the context currently active on this thread, or the per-thread
    /// fallback context (fallback()) when no runtime context is active.
    [[nodiscard]] static PMLContext& current();

    /// Return the explicit per-thread fallback context used when no context has
    /// been activated. Each thread gets its own instance, so process-wide
    /// singletons no longer share mutable state across threads.
    [[nodiscard]] static PMLContext& fallback();

    /// Return the currently active context pointer, or nullptr if none.
    [[nodiscard]] static PMLContext* current_ptr() noexcept;

    /// Activate @p ctx for the current thread. Pass nullptr to deactivate.
    static void set_current(PMLContext* ctx) noexcept;

  private:
    static thread_local PMLContext* s_current;
};

/// RAII helper that activates a PMLContext for the current scope and restores
/// the previous context on destruction.
class PMLContextScope {
  public:
    explicit PMLContextScope(PMLContext& ctx)
        : prev_(PMLContext::current_ptr()) {
        PMLContext::set_current(&ctx);
    }

    ~PMLContextScope() {
        PMLContext::set_current(prev_);
    }

    PMLContextScope(const PMLContextScope&) = delete;
    PMLContextScope& operator=(const PMLContextScope&) = delete;

  private:
    PMLContext* prev_;
};

} // namespace pml
