#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Module System — Module + ModuleLoader with caching and circular dep
// detection.
//
// Matches Python pml/module_loader.py exactly.
// ==========================================================================================================================================================================================================================================═

#include "error.h"
#include "types.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pml {

class Environment;

// ==========================================================================================================================================================================================================================================═
// Module — a loaded PML module with its environment and export set
// ==========================================================================================================================================================================================================================================═

class Module : public std::enable_shared_from_this<Module> {
public:
    std::string name;
    std::shared_ptr<Environment> env;
    std::unordered_set<std::string> exports;

    Module(std::string n, std::shared_ptr<Environment> e,
           std::unordered_set<std::string> ex = {});
    ~Module() = default;

    /// Get an exported symbol's value. Returns AccessError if not exported.
    [[nodiscard]] Result<Value> get(const std::string& symbol) const;

    /// Check if a symbol is exported from this module.
    [[nodiscard]] bool has(const std::string& symbol) const noexcept;

    friend std::ostream& operator<<(std::ostream& os, const Module& mod);
};

// ==========================================================================================================================================================================================================================================═
// ModuleLoader — loads PML modules with caching and circular dependency
// detection
// ==========================================================================================================================================================================================================================================═

class ModuleLoader : public std::enable_shared_from_this<ModuleLoader> {
public:
    explicit ModuleLoader(std::shared_ptr<Environment> global_env);

    /// Load a module, returning the cached version if already loaded.
    /// @param path      The module path (e.g., "lib/math.pml")
    /// @param from_file The file doing the importing (for relative resolution)
    [[nodiscard]] Result<std::shared_ptr<Module>> load(
        const std::string& path, const std::string& from_file = "");

    /// Check if a module path is already loaded (cached).
    [[nodiscard]] bool is_loaded(const std::string& path) const;

    /// Get a cached module by its resolved absolute path, or nullptr.
    [[nodiscard]] std::shared_ptr<Module> get_cached(
        const std::string& path) const;

    /// Check if a module path can be resolved to an existing file without
    /// actually loading it.
    [[nodiscard]] bool is_available(
        const std::string& path, const std::string& from_file = "") const;

    /// Return all currently loaded modules.
    [[nodiscard]] std::vector<std::shared_ptr<Module>> loaded_modules() const;

    /// Drop cached modules whose source file changed on disk (mtime differs or
    /// the file is gone), together with every cached module that transitively
    /// imports one of them. Unchanged modules stay cached.
    ///
    /// Call this between re-executions (e.g. watch mode) so subsequent imports
    /// reload modified modules into fresh module environments.
    ///
    /// @return Sorted list of resolved paths removed from the cache.
    [[nodiscard]] std::vector<std::string> invalidate_changed();

private:
    struct CacheEntry {
        std::shared_ptr<Module> module;
        std::filesystem::file_time_type mtime{};
        std::vector<std::string> dependencies;  ///< resolved paths imported by this module
    };

    struct LoadFrame {
        std::string path;
        std::vector<std::string> dependencies;
    };

    std::shared_ptr<Environment> m_global_env;
    std::unordered_map<std::string, CacheEntry> m_cache;
    std::unordered_set<std::string> m_loading;  // circular dep detection
    std::vector<LoadFrame> m_load_stack;        // active imports (dependency tracking)

    /// Resolve a module path to an absolute file path.
    /// Tries: absolute path, relative to from_file, then cwd (legacy).
    /// Returns ImportError if not found.
    [[nodiscard]] Result<std::string> resolve_path(
        const std::string& path, const std::string& from_file) const;

    /// Internal: parse, expand macros, and evaluate a module file.
    [[nodiscard]] Result<std::shared_ptr<Module>> do_load(
        const std::string& resolved_path, const std::string& original_path);
};

// ==========================================================================================================================================================================================================================================═
// Global ModuleLoader accessor
// ==========================================================================================================================================================================================================================================═

/// Get the ModuleLoader for the active PMLRuntime (via PMLContext).
/// When no runtime context is active (e.g. standalone unit tests), falls back
/// to a process-wide loader created from the root of `env` on first call.
[[nodiscard]] std::shared_ptr<ModuleLoader> get_global_loader(
    std::shared_ptr<Environment> env);

}  // namespace pml
