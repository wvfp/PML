#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Backend Capabilities
// ==========================================================================================================================================================================================================================================═

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// BackendCap — bitmask flags describing backend capabilities
// ==========================================================================================================================================================================================================================================═

/// Capability flags for render backends.
enum class BackendCap : uint16_t {
    RasterCPU      = 1 << 0,   ///< CPU-based raster rendering
    GPUAccel       = 1 << 1,   ///< GPU-accelerated rendering
    Shaders        = 1 << 2,   ///< GLSL shader compilation support
    VectorOutput   = 1 << 3,   ///< Vector graphics output (e.g., SVG)
    AnimationGIF   = 1 << 4,   ///< Animated GIF export
    FontRendering  = 1 << 5,   ///< Text / font rendering support
    LoadPNG        = 1 << 6,   ///< PNG image loading
    LoadImage      = 1 << 7,   ///< General raster image loading (PNG/JPEG/WebP/etc.)
    Tilemap        = 1 << 8,   ///< Tilemap rendering support
    RenderChannels = 1 << 9,   ///< Multi-channel / layer-channel rendering support
};

// ---- Bitmask operators ----------------------------------------------------------------------------------------------------------------─

/// Bitwise OR for combining capability flags.
[[nodiscard]] inline constexpr BackendCap operator|(BackendCap a, BackendCap b) noexcept
{
    return static_cast<BackendCap>(
        static_cast<uint16_t>(a) | static_cast<uint16_t>(b));
}

/// Bitwise AND for testing capability flags.
[[nodiscard]] inline constexpr BackendCap operator&(BackendCap a, BackendCap b) noexcept
{
    return static_cast<BackendCap>(
        static_cast<uint16_t>(a) & static_cast<uint16_t>(b));
}

/// Bitwise OR assignment.
inline constexpr BackendCap& operator|=(BackendCap& a, BackendCap b) noexcept
{
    a = a | b;
    return a;
}

/// Bitwise AND assignment.
inline constexpr BackendCap& operator&=(BackendCap& a, BackendCap b) noexcept
{
    a = a & b;
    return a;
}

/// Bitwise NOT (complement).
[[nodiscard]] inline constexpr BackendCap operator~(BackendCap a) noexcept
{
    return static_cast<BackendCap>(~static_cast<uint16_t>(a));
}

/// Convenience: check whether a capability flag is set in a bitmask.
[[nodiscard]] inline constexpr bool has_capability(BackendCap caps, BackendCap cap) noexcept
{
    return (static_cast<uint16_t>(caps) & static_cast<uint16_t>(cap)) != 0;
}

/// True if `available` contains every bit in `required` (required == 0 trivially true).
[[nodiscard]] inline constexpr bool has_all_capabilities(
    BackendCap available, BackendCap required) noexcept
{
    return (static_cast<uint16_t>(available) & static_cast<uint16_t>(required))
           == static_cast<uint16_t>(required);
}

/// Number of capability bits set — used to rank backends during negotiation.
[[nodiscard]] inline constexpr int capability_score(BackendCap caps) noexcept
{
    uint16_t bits = static_cast<uint16_t>(caps);
    int count = 0;
    while (bits != 0) {
        bits &= static_cast<uint16_t>(bits - 1);
        ++count;
    }
    return count;
}

// ==========================================================================================================================================================================================================================================═
// Capability descriptors — single source of truth for names and lookup
// ==========================================================================================================================================================================================================================================═

/// Descriptor pairing a capability flag with its canonical PML symbol name.
struct CapabilityDescriptor {
    BackendCap flag;
    std::string_view name;
};

/// All capability flags in canonical order (bit 0 upward).
inline constexpr std::array<CapabilityDescriptor, 10> kBackendCapabilities = {{
    {BackendCap::RasterCPU, "raster-cpu"},
    {BackendCap::GPUAccel, "gpu-accel"},
    {BackendCap::Shaders, "shaders"},
    {BackendCap::VectorOutput, "vector-output"},
    {BackendCap::AnimationGIF, "animation-gif"},
    {BackendCap::FontRendering, "font-rendering"},
    {BackendCap::LoadPNG, "load-png"},
    {BackendCap::LoadImage, "load-image"},
    {BackendCap::Tilemap, "tilemap"},
    {BackendCap::RenderChannels, "render-channels"},
}};

/// Canonical PML name for a single capability bit (empty for 0 or multi-bit masks).
[[nodiscard]] inline constexpr std::string_view capability_name(BackendCap cap) noexcept
{
    for (const auto& desc : kBackendCapabilities) {
        if (desc.flag == cap) {
            return desc.name;
        }
    }
    return {};
}

/// Look up a capability flag by PML name. Returns std::nullopt if unknown.
[[nodiscard]] inline constexpr std::optional<BackendCap> capability_from_name(
    std::string_view name) noexcept
{
    for (const auto& desc : kBackendCapabilities) {
        if (desc.name == name) {
            return desc.flag;
        }
    }
    return std::nullopt;
}

/// Comma-separated list of capability names present in `required` but missing from `available`.
[[nodiscard]] inline auto missing_capabilities_message(
    BackendCap available, BackendCap required) -> std::string
{
    std::string missing;
    for (const auto& desc : kBackendCapabilities) {
        if (has_capability(required, desc.flag) &&
            !has_capability(available, desc.flag)) {
            if (!missing.empty()) {
                missing += ", ";
            }
            missing += desc.name;
        }
    }
    return missing;
}

// ==========================================================================================================================================================================================================================================═
// BackendInfo — metadata describing a registered backend
// ==========================================================================================================================================================================================================================================═

/// Metadata describing a render backend.
struct BackendInfo {
    std::string name;           ///< Canonical backend name (e.g., "skia", "null")
    std::string description;    ///< Human-readable description
    BackendCap capabilities{static_cast<BackendCap>(0)};  ///< Supported capabilities
};

}  // namespace pml
