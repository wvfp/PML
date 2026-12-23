#include "aseprite_writer.h"

#include <nlohmann/json.hpp>

namespace pml {

std::string write_aseprite_json(const SpriteSheet& sheet, const AsepriteMeta& meta) {
    using json = nlohmann::json;

    json root;
    json frames = json::object();

    for (size_t i = 0; i < sheet.frames.size(); ++i) {
        const auto& f = sheet.frames[i];
        std::string name = meta.image + " " + std::to_string(i) + ".aseprite";
        frames[name] = {
            {"frame", {{"x", f.x}, {"y", f.y}, {"w", f.width}, {"h", f.height}}},
            {"rotated", false},
            {"trimmed", false},
            {"spriteSourceSize", {{"x", 0}, {"y", 0}, {"w", f.width}, {"h", f.height}}},
            {"sourceSize", {{"w", f.width}, {"h", f.height}}},
            {"duration", meta.frame_duration_ms}
        };
    }
    root["frames"] = frames;

    std::string layer_name = meta.layer_name;
    if (layer_name.empty()) {
        const std::size_t dot = meta.image.find_last_of('.');
        layer_name = dot == std::string::npos ? meta.image : meta.image.substr(0, dot);
    }

    json meta_json = {
        {"app", meta.app},
        {"version", meta.version},
        {"image", meta.image},
        {"format", meta.format},
        {"size", {{"w", sheet.surface->width}, {"h", sheet.surface->height}}},
        {"scale", "1"},
        {"layers", json::array({{{"name", layer_name}, {"opacity", 255}}})},
        {"frameTags", json::array()}
    };

    for (const auto& tag : meta.frame_tags) {
        meta_json["frameTags"].push_back({
            {"name", tag.name},
            {"from", tag.from},
            {"to", tag.to},
            {"direction", tag.direction}
        });
    }

    root["meta"] = meta_json;
    return root.dump(2);
}

} // namespace pml
