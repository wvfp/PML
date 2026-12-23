// ==========================================================================================================================================================================================================================================═
// Engine export adapters (M6) — TexturePacker JSON and Godot 4 SpriteFrames
// ==========================================================================================================================================================================================================================================═

#include "pml/project/exporters.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <sstream>

namespace pml::project_detail {
namespace {

using json = nlohmann::json;

std::string sheet_png_name(const ExportSheet& sheet) {
    const std::size_t slash = sheet.image_rel.find_last_of('/');
    return slash == std::string::npos ? sheet.image_rel : sheet.image_rel.substr(slash + 1);
}

std::string escape_godot_string(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

double round4(double v) {
    return std::round(v * 10000.0) / 10000.0;
}

// Texture keys must be unique inside one sheet, so qualify frame names with the
// owning asset id when the atlas merges several assets.
std::string frame_key(const ExportFrame& f) {
    return f.asset.empty() ? f.name : f.asset + "/" + f.name;
}

} // namespace

std::string write_texturepacker_json(const ExportSheet& sheet) {
    json frames = json::array();
    for (const auto& f : sheet.frames) {
        json fj = json::object();
        fj["filename"] = frame_key(f);
        fj["frame"] = json{{"x", f.x}, {"y", f.y}, {"w", f.w}, {"h", f.h}};
        fj["rotated"] = false;
        fj["trimmed"] = false;
        fj["spriteSourceSize"] = json{{"x", 0}, {"y", 0}, {"w", f.w}, {"h", f.h}};
        fj["sourceSize"] = json{{"w", f.w}, {"h", f.h}};
        fj["pivot"] = json{{"x", f.pivot_x}, {"y", f.pivot_y}};
        if (!f.state.empty()) fj["state"] = f.state;
        if (!f.direction.empty()) fj["direction"] = f.direction;
        if (!f.tags.empty()) fj["tags"] = f.tags;
        if (!f.collision.empty()) fj["collision"] = f.collision;
        frames.push_back(std::move(fj));
    }

    json animations = json::object();
    for (const auto& a : sheet.animations) {
        json names = json::array();
        for (int idx : a.frames) {
            if (idx >= 0 && static_cast<std::size_t>(idx) < sheet.frames.size()) {
                names.push_back(frame_key(sheet.frames[static_cast<std::size_t>(idx)]));
            }
        }
        animations[a.name] = std::move(names);
    }

    json meta = json::object();
    meta["app"] = "pml";
    meta["version"] = "1.0";
    meta["image"] = sheet_png_name(sheet);
    meta["format"] = "RGBA8888";
    meta["size"] = json{{"w", sheet.width}, {"h", sheet.height}};
    meta["scale"] = "1";
    meta["columns"] = sheet.columns;
    meta["rows"] = sheet.rows;
    meta["animations"] = std::move(animations);

    json out = json::object();
    out["frames"] = std::move(frames);
    out["meta"] = std::move(meta);
    return out.dump(2) + "\n";
}

std::string write_godot_spriteframes(const ExportSheet& sheet, const std::string& res_prefix) {
    std::ostringstream os;
    const std::size_t sub_count = sheet.frames.size();
    const int load_steps = static_cast<int>(1 + sub_count + 1);
    os << "[gd_resource type=\"SpriteFrames\" load_steps=" << load_steps << " format=3]\n\n";
    os << "[ext_resource type=\"Texture2D\" path=\"" << escape_godot_string(res_prefix + sheet.image_rel)
       << "\" id=\"1_atlas\"]\n";
    for (std::size_t i = 0; i < sheet.frames.size(); ++i) {
        const auto& f = sheet.frames[i];
        os << "\n[sub_resource type=\"AtlasTexture\" id=\"AtlasTexture_" << i << "\"]\n";
        os << "atlas = ExtResource(\"1_atlas\")\n";
        os << "region = Rect2(" << f.x << ", " << f.y << ", " << f.w << ", " << f.h << ")\n";
    }

    os << "\n[resource]\nanimations = [";
    for (std::size_t ai = 0; ai < sheet.animations.size(); ++ai) {
        const auto& a = sheet.animations[ai];
        const double speed = a.fps > 0.0 ? a.fps : 12.0;
        if (ai > 0) os << ", ";
        os << "{\n\"frames\": [";
        bool first = true;
        for (int idx : a.frames) {
            if (idx < 0 || static_cast<std::size_t>(idx) >= sheet.frames.size()) continue;
            const auto& f = sheet.frames[static_cast<std::size_t>(idx)];
            // Godot plays a frame for duration/speed seconds, so express the PML
            // duration (ms) in units of 1/speed.
            const double dur = round4(std::max(0.01, (f.duration_ms / 1000.0) * speed));
            if (!first) os << ", ";
            first = false;
            os << "{\n\"duration\": " << dur << ",\n\"texture\": SubResource(\"AtlasTexture_" << idx
               << "\")\n}";
        }
        os << "],\n\"loop\": " << (a.loop ? "true" : "false") << ",\n\"name\": &\""
           << escape_godot_string(a.name) << "\",\n\"speed\": " << round4(speed) << "\n}";
    }
    os << "]\n";
    return os.str();
}

} // namespace pml::project_detail