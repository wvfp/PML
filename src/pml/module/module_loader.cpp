// ==========================================================================================================================================================================================================================================═
// PML Module System — Module + ModuleLoader Implementation
// ==========================================================================================================================================================================================================================================═

#include "module_loader.h"

#include "pml/api/context.h"
#include "pml/core/source_manager.h"
#include "environment.h"
#include "evaluator.h"
#include "expander.h"
#include "lexer.h"
#include "parser.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace pml {

namespace fs = std::filesystem;

// ==========================================================================================================================================================================================================================================═
// Module
// ==========================================================================================================================================================================================================================================═

Module::Module(std::string n, std::shared_ptr<Environment> e,
               std::unordered_set<std::string> ex)
    : name(std::move(n))
    , env(std::move(e))
    , exports(std::move(ex)) {}

Result<Value> Module::get(const std::string& symbol) const {
    if (exports.find(symbol) == exports.end()) {
        return std::unexpected(access_error(
            std::format("'{}' is not exported from module '{}'", symbol, name)));
    }
    return env->lookup(symbol);
}

bool Module::has(const std::string& symbol) const noexcept {
    return exports.find(symbol) != exports.end();
}

std::ostream& operator<<(std::ostream& os, const Module& mod) {
    // Collect sorted export names for display
    std::vector<std::string> sorted_exports(mod.exports.begin(), mod.exports.end());
    std::sort(sorted_exports.begin(), sorted_exports.end());

    os << "<Module '" << mod.name << "' exports=[";
    for (size_t i = 0; i < sorted_exports.size(); ++i) {
        if (i > 0) os << " ";
        os << sorted_exports[i];
    }
    os << "]>";
    return os;
}

// ==========================================================================================================================================================================================================================================═
// ModuleLoader
// ==========================================================================================================================================================================================================================================═

ModuleLoader::ModuleLoader(std::shared_ptr<Environment> global_env)
    : m_global_env(std::move(global_env)) {}

bool ModuleLoader::is_loaded(const std::string& path) const {
    return m_cache.find(path) != m_cache.end();
}

std::shared_ptr<Module> ModuleLoader::get_cached(
    const std::string& path) const {
    auto it = m_cache.find(path);
    if (it != m_cache.end()) {
        return it->second.module;
    }
    return nullptr;
}

bool ModuleLoader::is_available(
    const std::string& path, const std::string& from_file) const {
    auto resolved = resolve_path(path, from_file);
    return resolved.has_value();
}

std::vector<std::shared_ptr<Module>> ModuleLoader::loaded_modules() const {
    std::vector<std::shared_ptr<Module>> result;
    result.reserve(m_cache.size());
    for (const auto& [_, entry] : m_cache) {
        result.push_back(entry.module);
    }
    return result;
}

std::vector<std::string> ModuleLoader::invalidate_changed() {
    // 1. Modules whose own source changed (or vanished) are stale.
    std::unordered_set<std::string> stale;
    for (const auto& [path, entry] : m_cache) {
        std::error_code ec;
        auto mtime = fs::last_write_time(path, ec);
        if (ec || mtime != entry.mtime) {
            stale.insert(path);
        }
    }

    // 2. Transitive closure: any module importing a stale module is stale too
    //    (its cached export values may have been computed from the old module).
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& [path, entry] : m_cache) {
            if (stale.contains(path)) {
                continue;
            }
            for (const auto& dep : entry.dependencies) {
                if (stale.contains(dep)) {
                    stale.insert(path);
                    grew = true;
                    break;
                }
            }
        }
    }

    std::vector<std::string> removed(stale.begin(), stale.end());
    std::sort(removed.begin(), removed.end());
    for (const auto& path : removed) {
        m_cache.erase(path);
    }
    return removed;
}

// ==========================================================================================================================================================================================================================================═
// resolve_path — search order:
//   1. absolute path as-is (and with ".pml")
//   2. relative to the importing file's directory (and with ".pml")
//   3. relative to the current working directory (legacy fallback)
//
// Relative imports resolve against the importing file, NOT the cwd, matching
// the documented semantics. CWD is kept only as a last-resort fallback for
// standalone scripts that import relative to the launch directory.
// ==========================================================================================================================================================================================================================================═

Result<std::string> ModuleLoader::resolve_path(
    const std::string& path, const std::string& from_file) const {

    // Helper lambda: check if a path is a regular file
    auto is_file = [](const fs::path& p) -> bool {
        std::error_code ec;
        bool result = fs::is_regular_file(p, ec);
        return result && !ec;
    };

    // Try a path, then path + ".pml" when no extension is present.
    auto try_base = [&](const fs::path& base, const std::string& p) -> std::optional<std::string> {
        fs::path candidate = base / p;
        if (is_file(candidate)) {
            return fs::absolute(candidate).string();
        }
        if (fs::path(p).extension() != ".pml") {
            fs::path with_ext = base / (p + ".pml");
            if (is_file(with_ext)) {
                return fs::absolute(with_ext).string();
            }
        }
        return std::nullopt;
    };

    // 1. Absolute paths resolve directly.
    fs::path candidate(path);
    if (candidate.is_absolute()) {
        if (is_file(candidate)) {
            return candidate.string();
        }
        if (candidate.extension() != ".pml") {
            auto with_ext = fs::path(path + ".pml");
            if (is_file(with_ext)) {
                return fs::absolute(with_ext).string();
            }
        }
        // Absolute path that does not exist: do not fall back to relative.
        std::string msg = std::format("Module not found: '{}'", path);
        return std::unexpected(import_error(std::move(msg)));
    }

    // 2. Relative to the importing file's directory (documented semantics).
    if (!from_file.empty()) {
        auto base_dir = fs::path(from_file).parent_path();
        if (auto found = try_base(base_dir, path)) {
            return *found;
        }
    }

    // 3. Relative to the current working directory (legacy fallback).
    if (auto found = try_base(fs::current_path(), path)) {
        return *found;
    }

    // Not found
    std::string msg = std::format("Module not found: '{}'", path);
    if (!from_file.empty()) {
        msg += std::format(" (imported from {})", from_file);
    }
    return std::unexpected(import_error(std::move(msg)));
}

// ==========================================================================================================================================================================================================================================═
// load — main entry point: resolve, cache-check, circular dep detection, do_load
// ==========================================================================================================================================================================================================================================═

Result<std::shared_ptr<Module>> ModuleLoader::load(
    const std::string& path, const std::string& from_file) {

    auto resolved = resolve_path(path, from_file);
    if (!resolved) {
        return std::unexpected(std::move(resolved).error());
    }
    const std::string& resolved_path = *resolved;

    // Record the dependency edge on the module currently being loaded, even
    // when the target is already cached (so later invalidation of the cached
    // dependency also invalidates its importers). Circular re-entry is
    // handled below and must not self-register as a dependency.
    if (!m_load_stack.empty() &&
        m_loading.find(resolved_path) == m_loading.end()) {
        auto& deps = m_load_stack.back().dependencies;
        if (std::find(deps.begin(), deps.end(), resolved_path) == deps.end()) {
            deps.push_back(resolved_path);
        }
    }

    // Check cache — idempotent loading
    auto cache_it = m_cache.find(resolved_path);
    if (cache_it != m_cache.end()) {
        return cache_it->second.module;
    }

    // Circular dependency detection
    if (m_loading.find(resolved_path) != m_loading.end()) {
        return std::unexpected(circular_import_error(resolved_path));
    }

    // Record the file's mtime at load time for later staleness checks.
    std::error_code ec;
    auto mtime = fs::last_write_time(resolved_path, ec);
    if (ec) {
        mtime = fs::file_time_type{};
    }

    // Mark as loading and push a frame to collect this module's dependencies.
    m_loading.insert(resolved_path);
    m_load_stack.push_back(LoadFrame{resolved_path, {}});

    // Perform the actual load
    auto module_result = do_load(resolved_path, path);

    // Pop the frame and unmark regardless of success/failure
    LoadFrame frame = std::move(m_load_stack.back());
    m_load_stack.pop_back();
    m_loading.erase(resolved_path);

    if (!module_result) {
        return std::unexpected(std::move(module_result).error());
    }

    // Cache the module with its mtime and dependency list. Each reload builds
    // a fresh module environment in do_load(), so definitions removed from the
    // file do not survive invalidation.
    auto module = *module_result;
    m_cache[resolved_path] =
        CacheEntry{module, mtime, std::move(frame.dependencies)};
    return module;
}

// ==========================================================================================================================================================================================================================================═
// do_load — internal: read, lex, parse, expand, evaluate
// ==========================================================================================================================================================================================================================================═

Result<std::shared_ptr<Module>> ModuleLoader::do_load(
    const std::string& resolved_path, const std::string& original_path) {

    // 1. Read the file
    std::ifstream file_stream(resolved_path, std::ios::in | std::ios::binary);
    if (!file_stream) {
        return std::unexpected(import_error(
            std::format("Cannot open module file: '{}'", resolved_path)));
    }
    std::stringstream buffer;
    buffer << file_stream.rdbuf();
    std::string source = buffer.str();

    // Cache source for error snippet display across file boundaries.
    get_global_source_manager().load_source(resolved_path, source);

    // 2. Lex
    Lexer lexer(source, resolved_path);
    auto tokens_result = lexer.tokenize();
    if (!tokens_result) {
        return std::unexpected(std::move(tokens_result).error());
    }

    // 3. Parse
    Parser parser(std::move(*tokens_result), resolved_path);
    auto ast_result = parser.parse();
    if (!ast_result) {
        return std::unexpected(std::move(ast_result).error());
    }

    // 4. Create isolated module environment
    auto module_env = std::make_shared<Environment>(m_global_env);

    // 5. Set __source_file__ for relative import resolution within the module
    module_env->define("__source_file__", Value(std::string(resolved_path)));

    // 6. Expand each top-level form right before evaluating it so macros
    //    defined earlier in this module are expanded once at load time.
    Expander expander(module_env);
    for (const auto& expr : *ast_result) {
        auto expanded = expander.expand(expr);
        if (!expanded) {
            return std::unexpected(std::move(expanded).error());
        }
        auto eval_result = eval_to_value(*expanded, module_env);
        if (!eval_result) {
            return std::unexpected(std::move(eval_result).error());
        }
    }

    // 8. Extract module name from original path (stem)
    std::string module_name = fs::path(original_path).stem().string();

    // 9. Create module — exports were set by (provide ...) during evaluation
    auto module = std::make_shared<Module>(
        std::move(module_name), module_env, module_env->exports);

    return module;
}

// ==========================================================================================================================================================================================================================================═
// Global ModuleLoader accessor
// ==========================================================================================================================================================================================================================================═

std::shared_ptr<ModuleLoader> get_global_loader(std::shared_ptr<Environment> env) {
    // Prefer the per-runtime loader owned by the active context. Without this,
    // module-available?/module-list and other callers would share one
    // process-wide loader (and its cache) across every PMLRuntime instance.
    if (auto* ctx = PMLContext::current_ptr()) {
        if (ctx->module_loader) {
            return ctx->module_loader;
        }
    }

    // Last-resort fallback when no PMLContext is active (e.g., standalone
    // tests): store the loader in the per-thread fallback context so fallback
    // state is not shared between threads.
    auto& fallback_ctx = PMLContext::fallback();
    if (!fallback_ctx.module_loader) {
        // Walk to the root (top-level) environment for the fallback loader.
        auto root = std::move(env);
        while (root && root->parent) {
            root = root->parent;
        }
        if (root) {
            fallback_ctx.module_loader = std::make_shared<ModuleLoader>(std::move(root));
        }
    }
    return fallback_ctx.module_loader;
}

}  // namespace pml
