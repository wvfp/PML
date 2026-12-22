// ==========================================================================================================================================================================================================================================═
// BackendRegistry — Singleton Implementation
// ==========================================================================================================================================================================================================================================═

#include "pml/backend/registry.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// Singleton
// ==========================================================================================================================================================================================================================================═

BackendRegistry& BackendRegistry::instance()
{
    static BackendRegistry reg;
    return reg;
}

// ==========================================================================================================================================================================================================================================═
// Registration
// ==========================================================================================================================================================================================================================================═

void BackendRegistry::add(
    std::string name,
    std::string description,
    BackendCap capabilities,
    BackendFactory factory)
{
    // Avoid duplicates — replace existing entry with the same name
    for (auto& entry : backends_) {
        if (entry.name == name) {
            entry.description = std::move(description);
            entry.capabilities = capabilities;
            entry.factory = std::move(factory);
            return;
        }
    }

    backends_.push_back(BackendEntry{
        .name = std::move(name),
        .description = std::move(description),
        .capabilities = capabilities,
        .factory = std::move(factory),
    });
}

bool BackendRegistry::register_backend(
    std::string name,
    std::string description,
    BackendCap capabilities,
    BackendFactory factory)
{
    instance().add(std::move(name), std::move(description),
                   capabilities, std::move(factory));
    return true;
}

// ==========================================================================================================================================================================================================================================═
// Instance creation
// ==========================================================================================================================================================================================================================================═

auto BackendRegistry::create(const std::string& name)
    -> std::unique_ptr<RenderBackend>
{
    for (const auto& entry : backends_) {
        if (entry.name == name) {
            return entry.factory();
        }
    }
    return nullptr;
}

auto BackendRegistry::find_best(BackendCap required) const
    -> std::optional<BackendInfo>
{
    const BackendEntry* best = nullptr;
    int best_score = -1;
    uint16_t best_mask = 0;

    for (const auto& entry : backends_) {
        if (!has_all_capabilities(entry.capabilities, required)) {
            continue;
        }
        const int score = capability_score(entry.capabilities);
        const uint16_t mask = static_cast<uint16_t>(entry.capabilities);
        if (best == nullptr || score > best_score ||
            (score == best_score && mask > best_mask)) {
            best = &entry;
            best_score = score;
            best_mask = mask;
        }
    }

    if (best == nullptr) {
        return std::nullopt;
    }
    return BackendInfo{
        .name = best->name,
        .description = best->description,
        .capabilities = best->capabilities,
    };
}

auto BackendRegistry::create_best(BackendCap required)
    -> std::unique_ptr<RenderBackend>
{
    const BackendEntry* best = nullptr;
    int best_score = -1;
    uint16_t best_mask = 0;

    // Pick the backend with the most capability bits set (among those
    // satisfying `required`). Count in the full 16-bit domain so high bits
    // (Tilemap/RenderChannels) are never truncated away.
    for (const auto& entry : backends_) {
        if (!has_all_capabilities(entry.capabilities, required)) {
            continue;
        }
        const int score = capability_score(entry.capabilities);
        const uint16_t mask = static_cast<uint16_t>(entry.capabilities);
        if (best == nullptr || score > best_score ||
            (score == best_score && mask > best_mask)) {
            best = &entry;
            best_score = score;
            best_mask = mask;
        }
    }

    if (best == nullptr) {
        return nullptr;
    }
    return best->factory();
}

// ==========================================================================================================================================================================================================================================═
// Queries
// ==========================================================================================================================================================================================================================================═

auto BackendRegistry::available() const -> std::vector<BackendInfo>
{
    std::vector<BackendInfo> result;
    result.reserve(backends_.size());
    for (const auto& entry : backends_) {
        result.push_back(BackendInfo{
            .name = entry.name,
            .description = entry.description,
            .capabilities = entry.capabilities,
        });
    }
    return result;
}

// ==========================================================================================================================================================================================================================================═
// Active backend
// ==========================================================================================================================================================================================================================================═

bool BackendRegistry::set_active(const std::string& name)
{
    for (const auto& entry : backends_) {
        if (entry.name == name) {
            active_instance_ = entry.factory();
            active_ = active_instance_.get();
            return true;
        }
    }
    return false;
}

auto BackendRegistry::active() -> RenderBackend&
{
    if (!active_) {
        // Lazily create the best available backend
        active_instance_ = create_best();
        active_ = active_instance_.get();
    }
    return *active_;
}

auto BackendRegistry::negotiate(BackendCap required, std::string_view operation)
    -> Result<RenderBackend*>
{
    RenderBackend& backend = active();
    const BackendInfo info = backend.info();

    if (has_all_capabilities(info.capabilities, required)) {
        return &backend;
    }

    const std::string missing =
        missing_capabilities_message(info.capabilities, required);
    std::string message;
    if (!operation.empty()) {
        message += std::string(operation);
        message += ": ";
    }
    message += "active backend '" + info.name +
               "' does not support required capabilities: " +
               (missing.empty() ? std::string("(unnamed)") : missing);

    std::optional<std::string> hint;
    if (auto alternative = find_best(required)) {
        if (alternative->name != info.name) {
            hint = "backend '" + alternative->name + "' supports the required capabilities";
        }
    }
    return std::unexpected(general_error(std::move(message), std::move(hint)));
}

}  // namespace pml
