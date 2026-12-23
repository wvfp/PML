#pragma once

// ==========================================================================================================================================================================================================================================═
// Engine export adapters (M6)
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// The build pipeline keeps one canonical description of a sprite sheet
// (pml.atlas/1) and derives engine-specific files from it. Adding a target means
// adding one pure serializer here, not touching the build loop.
// ==========================================================================================================================================================================================================================================═

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace pml::project_detail {

struct ExportFrame {
    std::string name;        ///< Atlas key, unique within the sheet
    std::string asset;       ///< Manifest display id
    std::string state;
    std::string direction;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    double pivot_x = 0.5;
    double pivot_y = 0.5;
    double duration_ms = 100.0;
    nlohmann::json collision = nlohmann::json::array();
    std::vector<std::string> tags;
};

struct ExportAnimation {
    std::string name;
    std::vector<int> frames; ///< Indices into ExportSheet::frames, in play order
    double fps = 12.0;
    bool loop = true;
};

struct ExportSheet {
    std::string id;
    std::string image_rel; ///< Sheet PNG relative to the output root, e.g. "_sheets/hero.png"
    int width = 0;
    int height = 0;
    int columns = 0;
    int rows = 0;
    std::vector<ExportFrame> frames;
    std::vector<ExportAnimation> animations;
};

/// TexturePacker JSON array format — consumed by Unity's TexturePacker importer,
/// Phaser, PixiJS, libGDX and most asset pipelines. Animations are emitted under
/// `meta.animations` keyed by animation name.
[[nodiscard]] std::string write_texturepacker_json(const ExportSheet& sheet);

/// Godot 4 `SpriteFrames` resource (`.tres`). `res_prefix` is prepended to
/// `image_rel` to form the ext_resource path (default `res://`).
[[nodiscard]] std::string write_godot_spriteframes(const ExportSheet& sheet,
                                                   const std::string& res_prefix = "res://");

} // namespace pml::project_detail