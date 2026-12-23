// ==========================================================================================================================================================================================================================================═
// PML Project Style Packs — implementation
// ==========================================================================================================================================================================================================================================═

#include "style_pack.h"

#include "style.h"
#include "palette.h"
#include "error.h"
#include "pml/evaluator/builtins_helpers.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <unordered_set>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// Internal helpers (anonymous namespace)
// ==========================================================================================================================================================================================================================================═

namespace {

using json = nlohmann::json;

// ---- Small string helpers ------------------------------------------------------------------------------------------------

std::vector<std::string> split_dotted(const std::string& path) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size()) {
        size_t dot = path.find('.', start);
        if (dot == std::string::npos) {
            parts.push_back(path.substr(start));
            break;
        }
        parts.push_back(path.substr(start, dot - start));
        start = dot + 1;
    }
    return parts;
}

bool valid_color_string(const std::string& s) {
    if (s.size() != 4 && s.size() != 7 && s.size() != 9)
        return false;
    if (s[0] != '#')
        return false;
    for (size_t i = 1; i < s.size(); ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(s[i])))
            return false;
    }
    return true;
}

bool valid_style_name(const std::string& s) {
    if (s.empty())
        return false;
    auto ok_first = [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    };
    if (!ok_first(static_cast<unsigned char>(s[0])))
        return false;
    for (size_t i = 1; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok)
            return false;
    }
    return true;
}

bool valid_semver(const std::string& s) {
    static const std::regex re(R"(^[0-9]+\.[0-9]+\.[0-9]+([+-][0-9A-Za-z.-]+)?$)");
    return std::regex_match(s, re);
}

// ---- Error helper -------------------------------------------------------------------------------------------------------

PMLException pack_error(const std::string& code, const std::string& message,
                        std::optional<std::string> hint = std::nullopt) {
    return general_error(code + ": " + message, std::move(hint));
}

PMLException schema_error(const std::string& source, const std::string& message,
                          std::optional<std::string> hint = std::nullopt) {
    std::string text = "style.schema.invalid: ";
    if (!source.empty())
        text += source + ": ";
    text += message;
    if (!hint.has_value()) {
        hint = "Fix the value according to the pml.style/1 schema (see schemas/pml.style.schema.json)";
    }
    return general_error(std::move(text), std::move(hint));
}

// ---- Built-in base token trees (cel / pixel / flat) ---------------------------------------------------------------------
//
// Built-in bases mirror the legacy StyleDescriptor presets:
//   cel   — thick outlines, cel shading, highlights, anti-aliased
//   pixel — 1px outline, pixel shading, no anti-alias, pixel grid 2
//   flat  — no outlines, flat shading, no highlights

const std::map<std::string, json>& builtin_trees() {
    static const std::map<std::string, json> trees = [] {
        std::map<std::string, json> m;

        const json materials = json::parse(R"({
            "wood":  {"base": "#8b5a2b", "highlight": "#c9955a", "shadow": "#4e3219", "roughness": 0.8,  "metalness": 0.0},
            "metal": {"base": "#9aa3b2", "highlight": "#e0e6ee", "shadow": "#4b5361", "roughness": 0.35, "metalness": 0.8},
            "stone": {"base": "#808892", "highlight": "#c0c7d0", "shadow": "#454b54", "roughness": 0.9,  "metalness": 0.0},
            "glass": {"base": "#9fd3e6", "highlight": "#ffffff", "shadow": "#39657a", "roughness": 0.1,  "metalness": 0.0},
            "cloth": {"base": "#a06a6a", "highlight": "#d9a3a3", "shadow": "#5c3838", "roughness": 0.95, "metalness": 0.0}
        })");

        m["cel"] = json::parse(R"({
            "palette": {"outline": "#1a1a1a", "roles": {}, "ramps": {}},
            "shape": {"outlineWidth": 2.5, "cornerRadius": 0, "pixelGrid": 1, "antiAlias": true},
            "light": {"direction": [0.3, -0.7], "highlight": "#ffffff", "shadowTint": "#000000", "shadowOpacity": 0.25},
            "detail": {"density": 0.5, "noise": 0.1, "motif": "none", "texture": "none"},
            "ui": {"panelFill": "#f2efe8", "panelStroke": "#1a1a1a", "text": "#1a1a1a", "fontScale": 1.0, "cornerRadius": 3},
            "constraints": {"paletteOnly": false, "margin": 0, "lock": []}
        })");
        m["cel"]["materials"] = materials;

        m["pixel"] = json::parse(R"({
            "palette": {"outline": "#000000", "roles": {}, "ramps": {}},
            "shape": {"outlineWidth": 1, "cornerRadius": 0, "pixelGrid": 2, "antiAlias": false},
            "light": {"direction": [0.3, -0.6], "highlight": "#ffffff", "shadowTint": "#000000", "shadowOpacity": 0.35},
            "detail": {"density": 0.4, "noise": 0.05, "motif": "none", "texture": "none"},
            "ui": {"panelFill": "#e8e8e0", "panelStroke": "#000000", "text": "#000000", "fontScale": 1.0, "cornerRadius": 0},
            "constraints": {"paletteOnly": false, "margin": 0, "lock": []}
        })");
        m["pixel"]["materials"] = json::parse(R"({
            "wood":  {"base": "#7a5a3a", "highlight": "#b08a5a", "shadow": "#3e2a1a", "roughness": 0.85, "metalness": 0.0},
            "metal": {"base": "#7c828e", "highlight": "#d0d6de", "shadow": "#3a3f48", "roughness": 0.4,  "metalness": 0.75},
            "stone": {"base": "#6c727c", "highlight": "#a4acb6", "shadow": "#333840", "roughness": 0.95, "metalness": 0.0},
            "glass": {"base": "#7fb9c9", "highlight": "#e8f6fa", "shadow": "#2c5562", "roughness": 0.15, "metalness": 0.0},
            "cloth": {"base": "#8a5c5c", "highlight": "#c08c8c", "shadow": "#442c2c", "roughness": 0.95, "metalness": 0.0}
        })");

        m["flat"] = json::parse(R"({
            "palette": {"outline": "#000000", "roles": {}, "ramps": {}},
            "shape": {"outlineWidth": 0, "cornerRadius": 0, "pixelGrid": 1, "antiAlias": true},
            "light": {"direction": [0.2, -0.8], "highlight": "#ffffff", "shadowTint": "#000000", "shadowOpacity": 0.15},
            "detail": {"density": 0.3, "noise": 0, "motif": "none", "texture": "none"},
            "ui": {"panelFill": "#ffffff", "panelStroke": "#000000", "text": "#111111", "fontScale": 1.0, "cornerRadius": 4},
            "constraints": {"paletteOnly": false, "margin": 0, "lock": []}
        })");
        m["flat"]["materials"] = materials;

        return m;
    }();
    return trees;
}

// ---- JSON merge / path helpers ------------------------------------------------------------------------------------------

json deep_merge(const json& base, const json& overlay) {
    if (base.is_object() && overlay.is_object()) {
        json out = base;
        for (auto it = overlay.begin(); it != overlay.end(); ++it) {
            const std::string& key = it.key();
            const json& val = it.value();
            auto existing = out.find(key);
            if (existing != out.end() && existing->is_object() && val.is_object()) {
                *existing = deep_merge(*existing, val);
            } else {
                out[key] = val;
            }
        }
        return out;
    }
    return overlay;
}

json extract_token_groups(const json& pack) {
    json tokens = json::object();
    for (const char* group : {"palette", "shape", "light", "detail", "materials", "ui", "constraints"}) {
        auto it = pack.find(group);
        if (it != pack.end())
            tokens[group] = *it;
    }
    return tokens;
}

StyleConstraints parse_constraints(const json& tokens) {
    StyleConstraints c;
    auto it = tokens.find("constraints");
    if (it == tokens.end() || !it->is_object())
        return c;
    for (auto f = it->begin(); f != it->end(); ++f) {
        if (f.key() == "paletteOnly" && f.value().is_boolean()) {
            c.palette_only = f.value().get<bool>();
        } else if (f.key() == "margin" && f.value().is_number_integer()) {
            c.margin = f.value().get<int>();
        } else if (f.key() == "minContrast" && f.value().is_number()) {
            c.min_contrast = f.value().get<double>();
        } else if (f.key() == "maxColors" && f.value().is_number_integer()) {
            c.max_colors = f.value().get<int>();
        } else if (f.key() == "lock" && f.value().is_array()) {
            for (const auto& entry : f.value()) {
                if (entry.is_string())
                    c.lock.push_back(entry.get<std::string>());
            }
        }
    }
    return c;
}

void append_unique(std::vector<std::string>& dst, const std::vector<std::string>& src) {
    for (const auto& s : src) {
        if (std::find(dst.begin(), dst.end(), s) == dst.end())
            dst.push_back(s);
    }
}

/// Set a dotted path in a token tree. Assumes the parent path already exists.
void set_token_path(json& tree, const std::string& path, const json& value) {
    auto parts = split_dotted(path);
    json* cur = &tree;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        auto it = cur->find(parts[i]);
        if (it == cur->end())
            return;
        cur = &(*it);
    }
    (*cur)[parts.back()] = value;
}

// ---- Validation helpers -------------------------------------------------------------------------------------------------

bool is_color_value(const json& v) {
    return v.is_string() && valid_color_string(v.get_ref<const std::string&>());
}

bool is_number_between(const json& v, double lo, double hi) {
    if (!v.is_number())
        return false;
    double d = v.get<double>();
    return d >= lo && d <= hi;
}

bool is_int_between(const json& v, long long lo, long long hi) {
    if (!v.is_number_integer())
        return false;
    long long n = v.get<long long>();
    return n >= lo && n <= hi;
}

Result<void> check_allowed_keys(const json& obj, std::initializer_list<const char*> allowed,
                                const std::string& what, const std::string& source) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool ok = false;
        for (const char* a : allowed) {
            if (it.key() == a) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            return std::unexpected(schema_error(
                source, what + ": unknown field '" + it.key() + "'",
                "Check the pml.style/1 schema for allowed fields; extension data belongs in \"extensions\""));
        }
    }
    return {};
}

Result<void> validate_color_field(const json& obj, const char* key, const std::string& what,
                                  const std::string& source) {
    auto it = obj.find(key);
    if (it == obj.end())
        return {};
    if (!is_color_value(*it)) {
        return std::unexpected(schema_error(
            source, what + "." + key + " must be a hex color (#RGB, #RRGGBB or #RRGGBBAA)"));
    }
    return {};
}

Result<void> validate_pack_palette(const json& palette, const std::string& source) {
    if (!palette.is_object())
        return std::unexpected(schema_error(source, "palette must be an object"));
    if (auto r = check_allowed_keys(palette, {"outline", "roles", "ramps"}, "palette", source); !r)
        return r;
    if (auto r = validate_color_field(palette, "outline", "palette", source); !r)
        return r;
    if (auto it = palette.find("roles"); it != palette.end()) {
        if (!it->is_object())
            return std::unexpected(schema_error(source, "palette.roles must be an object of colors"));
        for (auto r = it->begin(); r != it->end(); ++r) {
            if (!is_color_value(r.value())) {
                return std::unexpected(schema_error(
                    source, "palette.roles." + r.key() + " must be a hex color (#RGB, #RRGGBB or #RRGGBBAA)"));
            }
        }
    }
    if (auto it = palette.find("ramps"); it != palette.end()) {
        if (!it->is_object())
            return std::unexpected(schema_error(source, "palette.ramps must be an object of color arrays"));
        for (auto r = it->begin(); r != it->end(); ++r) {
            if (!r.value().is_array() || r.value().size() < 2) {
                return std::unexpected(schema_error(
                    source, "palette.ramps." + r.key() + " must be an array of at least 2 colors"));
            }
            for (const auto& stop : r.value()) {
                if (!is_color_value(stop)) {
                    return std::unexpected(schema_error(
                        source, "palette.ramps." + r.key() + " entries must each be a hex color"));
                }
            }
        }
    }
    return {};
}

Result<void> validate_pack_shape(const json& shape, const std::string& source) {
    if (!shape.is_object())
        return std::unexpected(schema_error(source, "shape must be an object"));
    if (auto r = check_allowed_keys(shape, {"outlineWidth", "cornerRadius", "pixelGrid", "antiAlias"},
                                    "shape", source); !r)
        return r;
    if (auto it = shape.find("outlineWidth"); it != shape.end()) {
        if (!is_number_between(*it, 0, 64))
            return std::unexpected(schema_error(source, "shape.outlineWidth must be a number in [0, 64]"));
    }
    if (auto it = shape.find("cornerRadius"); it != shape.end()) {
        if (!is_number_between(*it, 0, 256))
            return std::unexpected(schema_error(source, "shape.cornerRadius must be a number in [0, 256]"));
    }
    if (auto it = shape.find("pixelGrid"); it != shape.end()) {
        if (!is_int_between(*it, 1, 64))
            return std::unexpected(schema_error(source, "shape.pixelGrid must be an integer in [1, 64]"));
    }
    if (auto it = shape.find("antiAlias"); it != shape.end()) {
        if (!it->is_boolean())
            return std::unexpected(schema_error(source, "shape.antiAlias must be a boolean"));
    }
    return {};
}

Result<void> validate_pack_light(const json& light, const std::string& source) {
    if (!light.is_object())
        return std::unexpected(schema_error(source, "light must be an object"));
    if (auto r = check_allowed_keys(light, {"direction", "highlight", "shadowTint", "shadowOpacity"},
                                    "light", source); !r)
        return r;
    if (auto it = light.find("direction"); it != light.end()) {
        if (!it->is_array() || it->size() != 2 || !is_number_between((*it)[0], -1, 1) ||
            !is_number_between((*it)[1], -1, 1)) {
            return std::unexpected(schema_error(
                source, "light.direction must be an array of two numbers in [-1, 1]"));
        }
    }
    if (auto r = validate_color_field(light, "highlight", "light", source); !r)
        return r;
    if (auto r = validate_color_field(light, "shadowTint", "light", source); !r)
        return r;
    if (auto it = light.find("shadowOpacity"); it != light.end()) {
        if (!is_number_between(*it, 0, 1))
            return std::unexpected(schema_error(source, "light.shadowOpacity must be a number in [0, 1]"));
    }
    return {};
}

Result<void> validate_pack_detail(const json& detail, const std::string& source) {
    if (!detail.is_object())
        return std::unexpected(schema_error(source, "detail must be an object"));
    if (auto r = check_allowed_keys(detail, {"density", "noise", "motif", "texture"}, "detail", source); !r)
        return r;
    for (const char* key : {"density", "noise"}) {
        if (auto it = detail.find(key); it != detail.end()) {
            if (!is_number_between(*it, 0, 1))
                return std::unexpected(schema_error(source, std::string("detail.") + key + " must be a number in [0, 1]"));
        }
    }
    for (const char* key : {"motif", "texture"}) {
        if (auto it = detail.find(key); it != detail.end()) {
            if (!it->is_string())
                return std::unexpected(schema_error(source, std::string("detail.") + key + " must be a string"));
        }
    }
    return {};
}

Result<void> validate_pack_materials(const json& materials, const std::string& source) {
    if (!materials.is_object())
        return std::unexpected(schema_error(source, "materials must be an object of material definitions"));
    for (auto it = materials.begin(); it != materials.end(); ++it) {
        const std::string what = "materials." + it.key();
        const json& mat = it.value();
        if (!mat.is_object())
            return std::unexpected(schema_error(source, what + " must be an object"));
        if (auto r = check_allowed_keys(mat, {"base", "highlight", "shadow", "roughness", "metalness", "extensions"},
                                        what, source); !r)
            return r;
        for (const char* key : {"base", "highlight", "shadow"}) {
            if (auto r = validate_color_field(mat, key, what, source); !r)
                return r;
        }
        for (const char* key : {"roughness", "metalness"}) {
            if (auto f = mat.find(key); f != mat.end()) {
                if (!is_number_between(*f, 0, 1))
                    return std::unexpected(schema_error(source, what + "." + key + " must be a number in [0, 1]"));
            }
        }
        if (auto ext = mat.find("extensions"); ext != mat.end() && !ext->is_object())
            return std::unexpected(schema_error(source, what + ".extensions must be an object"));
    }
    return {};
}

Result<void> validate_pack_ui(const json& ui, const std::string& source) {
    if (!ui.is_object())
        return std::unexpected(schema_error(source, "ui must be an object"));
    if (auto r = check_allowed_keys(ui, {"panelFill", "panelStroke", "text", "fontScale", "cornerRadius"},
                                    "ui", source); !r)
        return r;
    for (const char* key : {"panelFill", "panelStroke", "text"}) {
        if (auto r = validate_color_field(ui, key, "ui", source); !r)
            return r;
    }
    if (auto it = ui.find("fontScale"); it != ui.end()) {
        if (!it->is_number() || it->get<double>() <= 0 || it->get<double>() > 8)
            return std::unexpected(schema_error(source, "ui.fontScale must be a number in (0, 8]"));
    }
    if (auto it = ui.find("cornerRadius"); it != ui.end()) {
        if (!is_number_between(*it, 0, 256))
            return std::unexpected(schema_error(source, "ui.cornerRadius must be a number in [0, 256]"));
    }
    return {};
}

Result<void> validate_pack_constraints(const json& constraints, const std::string& source) {
    if (!constraints.is_object())
        return std::unexpected(schema_error(source, "constraints must be an object"));
    if (auto r = check_allowed_keys(constraints, {"paletteOnly", "margin", "minContrast", "maxColors", "lock"},
                                    "constraints", source); !r)
        return r;
    if (auto it = constraints.find("paletteOnly"); it != constraints.end() && !it->is_boolean())
        return std::unexpected(schema_error(source, "constraints.paletteOnly must be a boolean"));
    if (auto it = constraints.find("margin"); it != constraints.end() && !is_int_between(*it, 0, 4096))
        return std::unexpected(schema_error(source, "constraints.margin must be an integer in [0, 4096]"));
    if (auto it = constraints.find("minContrast"); it != constraints.end() && !is_number_between(*it, 0, 21))
        return std::unexpected(schema_error(source, "constraints.minContrast must be a number in [0, 21]"));
    if (auto it = constraints.find("maxColors"); it != constraints.end() && !is_int_between(*it, 1, 4096))
        return std::unexpected(schema_error(source, "constraints.maxColors must be an integer in [1, 4096]"));
    if (auto it = constraints.find("lock"); it != constraints.end()) {
        if (!it->is_array())
            return std::unexpected(schema_error(source, "constraints.lock must be an array of group names"));
        std::set<std::string> seen;
        for (const auto& entry : *it) {
            if (!entry.is_string())
                return std::unexpected(schema_error(source, "constraints.lock entries must be strings"));
            const std::string& group = entry.get_ref<const std::string&>();
            bool ok = group == "palette" || group == "shape" || group == "light" ||
                      group == "detail" || group == "materials" || group == "ui";
            if (!ok) {
                return std::unexpected(schema_error(
                    source, "constraints.lock has unknown group '" + group + "'",
                    "Allowed groups: palette, shape, light, detail, materials, ui"));
            }
            if (!seen.insert(group).second)
                return std::unexpected(schema_error(source, "constraints.lock contains duplicate '" + group + "'"));
        }
    }
    return {};
}

// ---- Override value validation ------------------------------------------------------------------------------------------

Result<void> validate_override_value(const std::string& path, const json& value) {
    auto bad_value = [&](const std::string& detail) -> Result<void> {
        return std::unexpected(schema_error("", "invalid value for style override '" + path + "': " + detail));
    };
    auto bad_path = [&](const std::string& detail) -> Result<void> {
        return std::unexpected(pack_error("style.token.unknown", detail + " (override '" + path + "')"));
    };

    auto parts = split_dotted(path);
    if (parts.size() < 2)
        return bad_path("token path must be a dotted leaf path");
    const std::string& group = parts[0];
    if (group == "constraints")
        return bad_path("constraints cannot be overridden via styleOverrides");

    if (parts.size() == 2) {
        if (path == "palette.outline") {
            if (!is_color_value(value))
                return bad_value("expected a hex color");
            return {};
        }
        if (path == "shape.outlineWidth") {
            if (!is_number_between(value, 0, 64))
                return bad_value("expected a number in [0, 64]");
            return {};
        }
        if (path == "shape.cornerRadius") {
            if (!is_number_between(value, 0, 256))
                return bad_value("expected a number in [0, 256]");
            return {};
        }
        if (path == "shape.pixelGrid") {
            if (!is_int_between(value, 1, 64))
                return bad_value("expected an integer in [1, 64]");
            return {};
        }
        if (path == "shape.antiAlias") {
            if (!value.is_boolean())
                return bad_value("expected a boolean");
            return {};
        }
        if (path == "light.direction") {
            if (!value.is_array() || value.size() != 2 || !is_number_between(value[0], -1, 1) ||
                !is_number_between(value[1], -1, 1))
                return bad_value("expected [x, y] numbers in [-1, 1]");
            return {};
        }
        if (path == "light.highlight" || path == "light.shadowTint") {
            if (!is_color_value(value))
                return bad_value("expected a hex color");
            return {};
        }
        if (path == "light.shadowOpacity") {
            if (!is_number_between(value, 0, 1))
                return bad_value("expected a number in [0, 1]");
            return {};
        }
        if (path == "detail.density" || path == "detail.noise") {
            if (!is_number_between(value, 0, 1))
                return bad_value("expected a number in [0, 1]");
            return {};
        }
        if (path == "detail.motif" || path == "detail.texture") {
            if (!value.is_string())
                return bad_value("expected a string");
            return {};
        }
        if (path == "ui.panelFill" || path == "ui.panelStroke" || path == "ui.text") {
            if (!is_color_value(value))
                return bad_value("expected a hex color");
            return {};
        }
        if (path == "ui.fontScale") {
            if (!value.is_number() || value.get<double>() <= 0 || value.get<double>() > 8)
                return bad_value("expected a number in (0, 8]");
            return {};
        }
        if (path == "ui.cornerRadius") {
            if (!is_number_between(value, 0, 256))
                return bad_value("expected a number in [0, 256]");
            return {};
        }
        return bad_path("unknown token path");
    }

    if (parts.size() == 3) {
        const std::string& name = parts[1];
        const std::string& leaf = parts[2];
        if (name.empty() || leaf.empty())
            return bad_path("unknown token path");
        if (group == "palette" && name == "roles") {
            if (!is_color_value(value))
                return bad_value("expected a hex color");
            return {};
        }
        if (group == "palette" && name == "ramps") {
            if (!value.is_array() || value.size() < 2)
                return bad_value("expected an array of at least 2 colors");
            for (const auto& stop : value) {
                if (!is_color_value(stop))
                    return bad_value("ramp entries must be hex colors");
            }
            return {};
        }
        if (group == "materials") {
            if (leaf == "base" || leaf == "highlight" || leaf == "shadow") {
                if (!is_color_value(value))
                    return bad_value("expected a hex color");
                return {};
            }
            if (leaf == "roughness" || leaf == "metalness") {
                if (!is_number_between(value, 0, 1))
                    return bad_value("expected a number in [0, 1]");
                return {};
            }
            return bad_path("unknown material token '" + leaf + "'");
        }
        return bad_path("unknown token path");
    }

    return bad_path("unknown token path");
}

// ---- Resolution ---------------------------------------------------------------------------------------------------------

std::vector<std::string> normalize_extends(const json& pack) {
    std::vector<std::string> out;
    auto it = pack.find("extends");
    if (it == pack.end())
        return out;
    if (it->is_string()) {
        out.push_back(it->get<std::string>());
    } else if (it->is_array()) {
        for (const auto& e : *it) {
            if (e.is_string())
                out.push_back(e.get<std::string>());
        }
    }
    return out;
}

struct ResolveState {
    const std::map<std::string, json>& packs;
    std::map<std::string, StylePack> done;
    std::vector<std::string> stack;
};

Result<StylePack> resolve_named(ResolveState& st, const std::string& name) {
    if (auto it = st.done.find(name); it != st.done.end())
        return it->second;

    const auto& builtins = builtin_trees();
    if (auto bit = builtins.find(name); bit != builtins.end()) {
        StylePack pack;
        pack.name = name;
        pack.description = "Built-in " + name + " base style";
        pack.version = "1.0.0";
        pack.base = name;
        pack.tokens = bit->second;
        pack.constraints = parse_constraints(pack.tokens);
        st.done[name] = pack;
        return pack;
    }

    auto raw_it = st.packs.find(name);
    if (raw_it == st.packs.end()) {
        return std::unexpected(pack_error(
            "style.pack.unknown", "unknown style '" + name + "'",
            "Load the pack first (pml.style/1) or use a built-in base: cel, pixel, flat"));
    }

    auto cyc = std::find(st.stack.begin(), st.stack.end(), name);
    if (cyc != st.stack.end()) {
        std::string chain;
        bool started = false;
        for (const auto& entry : st.stack) {
            if (entry == name)
                started = true;
            if (started) {
                if (!chain.empty())
                    chain += " -> ";
                chain += entry;
            }
        }
        if (!chain.empty())
            chain += " -> ";
        chain += name;
        return std::unexpected(pack_error(
            "style.extends.cycle", "style inheritance cycle: " + chain,
            "Remove one of the extends references so the inheritance graph is acyclic"));
    }

    st.stack.push_back(name);
    const json& raw = raw_it->second;
    StylePack pack;
    pack.name = name;
    if (auto d = raw.find("description"); d != raw.end() && d->is_string())
        pack.description = d->get<std::string>();
    if (auto v = raw.find("version"); v != raw.end() && v->is_string())
        pack.version = v->get<std::string>();
    pack.extends = normalize_extends(raw);

    json merged = json::object();
    std::vector<std::string> locks;
    std::string base;

    for (const auto& parent_name : pack.extends) {
        auto parent = resolve_named(st, parent_name);
        if (!parent) {
            st.stack.pop_back();
            // Preserve cycle diagnostics from deeper in the chain.
            if (parent.error().message.rfind("style.extends.cycle", 0) == 0)
                return std::unexpected(parent.error());
            return std::unexpected(pack_error(
                "style.extends.unknown",
                "style '" + name + "' extends unknown style '" + parent_name + "'",
                "Available style packs and built-in bases must be loaded before resolution"));
        }
        merged = deep_merge(merged, parent->tokens);
        append_unique(locks, parent->constraints.lock);
        if (!parent->base.empty())
            base = parent->base;
    }

    json own = extract_token_groups(raw);
    StyleConstraints own_constraints = parse_constraints(own);
    merged = deep_merge(merged, own);
    append_unique(locks, own_constraints.lock);

    if (!locks.empty() || merged.contains("constraints")) {
        if (!merged.contains("constraints") || !merged["constraints"].is_object())
            merged["constraints"] = json::object();
        merged["constraints"]["lock"] = locks;
    }

    pack.base = base;
    pack.tokens = std::move(merged);
    pack.constraints = parse_constraints(pack.tokens);

    st.stack.pop_back();
    st.done[name] = pack;
    return pack;
}

// ---- JSON token -> PML Value --------------------------------------------------------------------------------------------

Result<Value> json_token_to_value(const json& v) {
    if (v.is_string())
        return Value(v.get<std::string>());
    if (v.is_boolean())
        return Value(v.get<bool>());
    if (v.is_number_integer())
        return Value(static_cast<int64_t>(v.get<int64_t>()));
    if (v.is_number_unsigned())
        return Value(static_cast<int64_t>(v.get<uint64_t>()));
    if (v.is_number_float())
        return Value(v.get<double>());
    if (v.is_array()) {
        std::vector<Value> elems;
        elems.reserve(v.size());
        for (const auto& e : v) {
            auto ev = json_token_to_value(e);
            if (!ev)
                return std::unexpected(ev.error());
            elems.push_back(std::move(*ev));
        }
        return make_list_value(std::move(elems));
    }
    return std::unexpected(general_error(
        "style.token.unknown: token value is not a scalar or list",
        "Access a leaf token such as \"shape.outlineWidth\" or \"palette.roles.primary\""));
}

// ---- Builtin argument helpers -------------------------------------------------------------------------------------------

std::optional<std::string> arg_to_string(const Value& v) {
    if (const auto* s = v.as_string())
        return *s;
    if (const auto* sym = v.as_symbol())
        return sym->name;
    return std::nullopt;
}

void def_builtin(std::shared_ptr<Environment>& env, const std::string& name,
                 BuiltinProcedure::BuiltinFn fn) {
    env->define(name, Value(std::make_shared<BuiltinProcedure>(name, std::move(fn), false)));
}

} // anonymous namespace

// ==========================================================================================================================================================================================================================================═
// Color helpers
// ==========================================================================================================================================================================================================================================═

std::optional<Rgba> parse_style_color(std::string_view hex) {
    auto hex_val = [](char c) -> int {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    if (hex.empty() || hex[0] != '#')
        return std::nullopt;
    auto read_pair = [&](size_t pos) -> int {
        int hi = hex_val(hex[pos]);
        int lo = hex_val(hex[pos + 1]);
        if (hi < 0 || lo < 0)
            return -1;
        return hi * 16 + lo;
    };
    if (hex.size() == 4) {
        int r = hex_val(hex[1]);
        int g = hex_val(hex[2]);
        int b = hex_val(hex[3]);
        if (r < 0 || g < 0 || b < 0)
            return std::nullopt;
        return Rgba{static_cast<uint8_t>(r * 17), static_cast<uint8_t>(g * 17),
                    static_cast<uint8_t>(b * 17), 255};
    }
    if (hex.size() == 7 || hex.size() == 9) {
        int r = read_pair(1);
        int g = read_pair(3);
        int b = read_pair(5);
        if (r < 0 || g < 0 || b < 0)
            return std::nullopt;
        int a = 255;
        if (hex.size() == 9) {
            a = read_pair(7);
            if (a < 0)
                return std::nullopt;
        }
        return Rgba{static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b),
                    static_cast<uint8_t>(a)};
    }
    return std::nullopt;
}

std::string canonical_rgb_hex(std::string_view hex) {
    auto c = parse_style_color(hex);
    if (!c)
        return "";
    return std::format("#{:02x}{:02x}{:02x}", c->r, c->g, c->b);
}

// ==========================================================================================================================================================================================================================================═
// StyleConstraints / StylePack
// ==========================================================================================================================================================================================================================================═

bool StyleConstraints::is_locked(const std::string& group) const {
    return std::find(lock.begin(), lock.end(), group) != lock.end();
}

const json* StylePack::find_token(const std::string& path) const {
    if (path.empty())
        return nullptr;
    const json* cur = &tokens;
    size_t start = 0;
    while (true) {
        size_t dot = path.find('.', start);
        std::string key = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (key.empty() || !cur->is_object())
            return nullptr;
        auto it = cur->find(key);
        if (it == cur->end())
            return nullptr;
        cur = &(*it);
        if (dot == std::string::npos)
            break;
        start = dot + 1;
    }
    return cur;
}

bool StylePack::anti_aliased() const {
    const json* v = find_token("shape.antiAlias");
    if (v && v->is_boolean())
        return v->get<bool>();
    return true;
}

Result<json> StylePack::token(const std::string& path) const {
    const json* v = find_token(path);
    if (!v || v->is_object() || v->is_null()) {
        std::string available;
        auto add = [&](const char* p) {
            if (find_token(p) && !find_token(p)->is_object()) {
                if (!available.empty())
                    available += ", ";
                available += p;
            }
        };
        for (const char* p : {"palette.outline", "shape.outlineWidth", "shape.cornerRadius",
                              "shape.pixelGrid", "shape.antiAlias", "light.direction",
                              "light.highlight", "light.shadowTint", "light.shadowOpacity",
                              "detail.density", "detail.noise", "detail.motif", "detail.texture"}) {
            add(p);
        }
        return std::unexpected(pack_error(
            "style.token.unknown",
            "unknown token path '" + path + "' in style '" + name + "'",
            available.empty() ? "Use a dotted token path from the style pack (see describe_style)"
                              : "Available scalar tokens include: " + available));
    }
    return *v;
}

Result<std::string> StylePack::palette_role(const std::string& role) const {
    std::string available;
    if (auto roles = tokens.find("palette"); roles != tokens.end() && roles->is_object()) {
        if (auto r = roles->find("roles"); r != roles->end() && r->is_object()) {
            for (auto it = r->begin(); it != r->end(); ++it) {
                if (!available.empty())
                    available += ", ";
                available += it.key();
            }
        }
    }
    const json* v = role.empty() ? nullptr : find_token("palette.roles." + role);
    if (!v || !v->is_string()) {
        return std::unexpected(pack_error(
            "style.palette.unmapped",
            "style '" + name + "' has no palette role '" + role + "'",
            available.empty() ? "Add palette.roles." + role + " to the style pack"
                              : "Available roles: " + available));
    }
    return v->get<std::string>();
}

Result<std::vector<std::string>> StylePack::palette_ramp(const std::string& ramp) const {
    std::string available;
    if (auto pal = tokens.find("palette"); pal != tokens.end() && pal->is_object()) {
        if (auto r = pal->find("ramps"); r != pal->end() && r->is_object()) {
            for (auto it = r->begin(); it != r->end(); ++it) {
                if (!available.empty())
                    available += ", ";
                available += it.key();
            }
        }
    }
    const json* v = ramp.empty() ? nullptr : find_token("palette.ramps." + ramp);
    if (!v || !v->is_array()) {
        return std::unexpected(pack_error(
            "style.palette.unmapped",
            "style '" + name + "' has no palette ramp '" + ramp + "'",
            available.empty() ? "Add palette.ramps." + ramp + " to the style pack"
                              : "Available ramps: " + available));
    }
    std::vector<std::string> stops;
    stops.reserve(v->size());
    for (const auto& stop : *v) {
        if (stop.is_string())
            stops.push_back(stop.get<std::string>());
    }
    return stops;
}

std::vector<std::string> StylePack::palette_colors() const {
    std::vector<std::string> raw;
    auto add_color = [&](const json& v) {
        if (v.is_string())
            raw.push_back(v.get<std::string>());
    };
    auto add_color_field = [&](const json& obj, const char* key) {
        auto it = obj.find(key);
        if (it != obj.end())
            add_color(*it);
    };

    if (auto pal = tokens.find("palette"); pal != tokens.end() && pal->is_object()) {
        add_color_field(*pal, "outline");
        if (auto roles = pal->find("roles"); roles != pal->end() && roles->is_object()) {
            for (auto it = roles->begin(); it != roles->end(); ++it)
                add_color(it.value());
        }
        if (auto ramps = pal->find("ramps"); ramps != pal->end() && ramps->is_object()) {
            for (auto it = ramps->begin(); it != ramps->end(); ++it) {
                if (!it.value().is_array())
                    continue;
                for (const auto& stop : it.value())
                    add_color(stop);
            }
        }
    }
    if (auto light = tokens.find("light"); light != tokens.end() && light->is_object()) {
        add_color_field(*light, "highlight");
        add_color_field(*light, "shadowTint");
    }
    if (auto materials = tokens.find("materials"); materials != tokens.end() && materials->is_object()) {
        for (auto it = materials->begin(); it != materials->end(); ++it) {
            if (!it.value().is_object())
                continue;
            add_color_field(it.value(), "base");
            add_color_field(it.value(), "highlight");
            add_color_field(it.value(), "shadow");
        }
    }
    if (auto ui = tokens.find("ui"); ui != tokens.end() && ui->is_object()) {
        add_color_field(*ui, "panelFill");
        add_color_field(*ui, "panelStroke");
        add_color_field(*ui, "text");
    }

    std::vector<std::string> out;
    std::set<std::string> seen;
    for (const auto& c : raw) {
        std::string canon = canonical_rgb_hex(c);
        if (!canon.empty() && seen.insert(canon).second)
            out.push_back(std::move(canon));
    }
    return out;
}

// ==========================================================================================================================================================================================================================================═
// Validation
// ==========================================================================================================================================================================================================================================═

Result<json> validate_style_pack_json(const json& pack_json, const std::string& source) {
    if (!pack_json.is_object()) {
        return std::unexpected(schema_error(
            source, "style pack must be a JSON object",
            "Expected a pml.style/1 object with \"schema\" and \"name\" fields"));
    }
    if (auto r = check_allowed_keys(pack_json,
                                    {"schema", "name", "description", "version", "extends", "palette",
                                     "shape", "light", "detail", "materials", "ui", "constraints",
                                     "extensions"},
                                    "style pack", source);
        !r) {
        return std::unexpected(r.error());
    }

    auto schema_it = pack_json.find("schema");
    if (schema_it == pack_json.end()) {
        return std::unexpected(schema_error(source, "missing required field 'schema'"));
    }
    if (!schema_it->is_string() || schema_it->get<std::string>() != "pml.style/1") {
        return std::unexpected(schema_error(
            source, "\"schema\" must be \"pml.style/1\"",
            "Every style pack must declare \"schema\": \"pml.style/1\""));
    }

    auto name_it = pack_json.find("name");
    if (name_it == pack_json.end()) {
        return std::unexpected(schema_error(source, "missing required field 'name'"));
    }
    if (!name_it->is_string() || !valid_style_name(name_it->get<std::string>())) {
        return std::unexpected(schema_error(
            source, "\"name\" must match [a-z0-9][a-z0-9._-]*",
            "Use a lowercase identifier such as \"forest-cel\""));
    }
    const std::string& name = name_it->get_ref<const std::string&>();
    if (StyleRegistry::is_builtin_style_name(name)) {
        std::string prefix = source.empty() ? "" : source + ": ";
        return std::unexpected(pack_error(
            "style.name.reserved", prefix + "style name '" + name + "' is reserved for a built-in base style",
            "Built-in base names are cel, pixel and flat; extend them instead of redefining them"));
    }

    if (auto it = pack_json.find("description"); it != pack_json.end() && !it->is_string())
        return std::unexpected(schema_error(source, "\"description\" must be a string"));
    if (auto it = pack_json.find("version"); it != pack_json.end()) {
        if (!it->is_string() || !valid_semver(it->get<std::string>()))
            return std::unexpected(schema_error(source, "\"version\" must be a semantic version (e.g. 1.0.0)"));
    }
    if (auto it = pack_json.find("extends"); it != pack_json.end()) {
        if (it->is_string()) {
            if (it->get<std::string>().empty())
                return std::unexpected(schema_error(source, "\"extends\" must not be empty"));
        } else if (it->is_array()) {
            if (it->empty())
                return std::unexpected(schema_error(source, "\"extends\" array must not be empty"));
            for (const auto& e : *it) {
                if (!e.is_string() || e.get<std::string>().empty())
                    return std::unexpected(schema_error(source, "\"extends\" entries must be non-empty strings"));
            }
        } else {
            return std::unexpected(schema_error(source, "\"extends\" must be a style name or an array of names"));
        }
    }
    if (auto it = pack_json.find("extensions"); it != pack_json.end() && !it->is_object())
        return std::unexpected(schema_error(source, "\"extensions\" must be an object"));

    struct GroupValidator {
        const char* key;
        Result<void> (*fn)(const json&, const std::string&);
    };
    const GroupValidator validators[] = {
        {"palette", validate_pack_palette},
        {"shape", validate_pack_shape},
        {"light", validate_pack_light},
        {"detail", validate_pack_detail},
        {"materials", validate_pack_materials},
        {"ui", validate_pack_ui},
        {"constraints", validate_pack_constraints},
    };
    for (const auto& gv : validators) {
        auto it = pack_json.find(gv.key);
        if (it == pack_json.end())
            continue;
        auto r = gv.fn(*it, source);
        if (!r)
            return std::unexpected(r.error());
    }

    return extract_token_groups(pack_json);
}

// ==========================================================================================================================================================================================================================================═
// Overrides
// ==========================================================================================================================================================================================================================================═

Result<StylePack> apply_style_overrides(const StylePack& base, const json& overrides) {
    if (overrides.is_null())
        return base;
    if (!overrides.is_object()) {
        return std::unexpected(schema_error(
            "", "styleOverrides must be an object mapping dotted token paths to values"));
    }
    if (overrides.empty())
        return base;

    StylePack out = base;
    for (auto it = overrides.begin(); it != overrides.end(); ++it) {
        const std::string& path = it.key();
        const json& value = it.value();

        // 1. Syntactic path + value validation.
        auto vv = validate_override_value(path, value);
        if (!vv)
            return std::unexpected(vv.error());

        // 2. Token must exist in the resolved pack.
        const json* existing = base.find_token(path);
        if (!existing || existing->is_object() || existing->is_null()) {
            return std::unexpected(pack_error(
                "style.token.unknown",
                "unknown token path '" + path + "' in style '" + base.name + "'",
                "styleOverrides may only override existing token leaves of the selected style pack"));
        }

        // 3. Locked groups may not be overridden.
        auto parts = split_dotted(path);
        const std::string& group = parts[0];
        if (base.constraints.is_locked(group)) {
            std::string locked;
            for (const auto& g : base.constraints.lock) {
                if (!locked.empty())
                    locked += ", ";
                locked += g;
            }
            return std::unexpected(pack_error(
                "style.override.locked",
                "token '" + path + "' belongs to locked group '" + group + "' (style '" + base.name +
                    "' locks: " + locked + ")",
                "Remove the override, override an unlocked token group, or derive a new style pack without that lock"));
        }

        set_token_path(out.tokens, path, value);
    }
    out.constraints = parse_constraints(out.tokens);
    return out;
}

// ==========================================================================================================================================================================================================================================═
// Projection into legacy registries
// ==========================================================================================================================================================================================================================================═

StyleDescriptor style_descriptor_from_pack(const StylePack& pack) {
    StyleDescriptor d;

    auto get_double = [&](const char* path, double fallback) {
        const json* v = pack.find_token(path);
        return (v && v->is_number()) ? v->get<double>() : fallback;
    };
    auto get_bool = [&](const char* path, bool fallback) {
        const json* v = pack.find_token(path);
        return (v && v->is_boolean()) ? v->get<bool>() : fallback;
    };
    auto get_string = [&](const char* path, const std::string& fallback) {
        const json* v = pack.find_token(path);
        return (v && v->is_string()) ? v->get<std::string>() : fallback;
    };

    const std::string base = pack.base.empty() ? "cel" : pack.base;
    d.outline_width = static_cast<float>(get_double("shape.outlineWidth", 0.0));
    d.outline_color = get_string("palette.outline", "#1a1a1a");
    d.outline_style = d.outline_width > 0.0f ? "solid" : "none";
    d.shading = base == "pixel" ? "pixel" : (base == "flat" ? "flat" : "cel");
    d.highlight = base == "cel";
    d.pixel_size = static_cast<int>(get_double("shape.pixelGrid", 1.0));
    d.anti_alias = get_bool("shape.antiAlias", true);
    d.corner_radius = static_cast<float>(get_double("shape.cornerRadius", 0.0));
    return d;
}

std::shared_ptr<Palette> palette_from_pack(const StylePack& pack) {
    std::unordered_map<std::string, std::string> colors;
    if (const json* outline = pack.find_token("palette.outline"); outline && outline->is_string())
        colors["outline"] = outline->get<std::string>();
    if (auto pal = pack.tokens.find("palette"); pal != pack.tokens.end() && pal->is_object()) {
        if (auto roles = pal->find("roles"); roles != pal->end() && roles->is_object()) {
            for (auto it = roles->begin(); it != roles->end(); ++it) {
                if (it.value().is_string())
                    colors[it.key()] = it.value().get<std::string>();
            }
        }
        if (auto ramps = pal->find("ramps"); ramps != pal->end() && ramps->is_object()) {
            for (auto it = ramps->begin(); it != ramps->end(); ++it) {
                if (!it.value().is_array())
                    continue;
                for (size_t i = 0; i < it.value().size(); ++i) {
                    if (it.value()[i].is_string())
                        colors[it.key() + "." + std::to_string(i)] = it.value()[i].get<std::string>();
                }
            }
        }
    }
    return std::make_shared<Palette>(pack.name, std::move(colors));
}

// ==========================================================================================================================================================================================================================================═
// StyleRegistry — style pack storage / resolution
// ==========================================================================================================================================================================================================================================═

bool StyleRegistry::is_builtin_style_name(const std::string& name) {
    return builtin_trees().find(name) != builtin_trees().end();
}

const json& StyleRegistry::builtin_style_tokens(const std::string& name) {
    auto it = builtin_trees().find(name);
    if (it != builtin_trees().end())
        return it->second;
    return builtin_trees().at("cel");
}

Result<std::string> StyleRegistry::define_style_pack(const json& pack_json, const std::string& source) {
    auto tokens = validate_style_pack_json(pack_json, source);
    if (!tokens)
        return std::unexpected(tokens.error());

    const std::string name = pack_json.at("name").get<std::string>();
    m_packs[name] = pack_json;
    m_resolved.clear();
    // Loading/reloading a pack takes precedence over an older legacy descriptor
    // or projection of the same name.
    m_styles.erase(name);
    m_projected.erase(name);
    return name;
}

Result<std::string> StyleRegistry::load_style_pack_file(const std::string& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        return std::unexpected(general_error(
            "style.schema.invalid: cannot read style pack '" + path + "'",
            "Check that the file exists and is readable"));
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    json parsed = json::parse(text, nullptr, false);
    if (parsed.is_discarded()) {
        return std::unexpected(schema_error(path, "invalid JSON syntax",
                                            "Fix the JSON syntax in the style pack file"));
    }
    return define_style_pack(parsed, path);
}

bool StyleRegistry::has_style_pack(const std::string& name) const {
    return is_builtin_style_name(name) || m_packs.find(name) != m_packs.end();
}

Result<StylePack> StyleRegistry::resolve_style_pack(const std::string& name) const {
    auto cached = m_resolved.find(name);
    if (cached != m_resolved.end())
        return cached->second;

    ResolveState st{m_packs, {}, {}};
    auto resolved = resolve_named(st, name);
    if (!resolved)
        return std::unexpected(resolved.error());

    // Cache the whole resolved chain computed in this pass.
    for (auto& [n, pack] : st.done)
        m_resolved[n] = pack;
    return *resolved;
}

Result<StylePack> StyleRegistry::effective_style_pack(const std::string& name,
                                                      const json& overrides) const {
    auto resolved = resolve_style_pack(name);
    if (!resolved)
        return std::unexpected(resolved.error());
    return apply_style_overrides(*resolved, overrides);
}

std::vector<std::string> StyleRegistry::style_pack_names() const {
    std::vector<std::string> names;
    names.reserve(m_packs.size());
    for (const auto& [name, _] : m_packs)
        names.push_back(name);
    return names;
}

void StyleRegistry::project_style(const StylePack& pack) {
    m_styles[pack.name] = style_descriptor_from_pack(pack);
    m_projected.insert(pack.name);

    auto palette = palette_from_pack(pack);
    auto& palettes = PaletteManager::instance();
    palettes.define(pack.name, palette);
    palettes.set_active(std::move(palette));
}

// ==========================================================================================================================================================================================================================================═
// Active style / asset binding
// ==========================================================================================================================================================================================================================================═

Result<StylePack> current_style_pack() {
    const auto& binding = PMLContext::current().asset_binding;
    if (binding.effective_pack)
        return *binding.effective_pack;
    if (binding.style_name.empty()) {
        return std::unexpected(pack_error(
            "style.pack.missing", "no active style pack",
            "Select a style pack first, e.g. (use-style-pack \"forest-cel\") or via the project build pipeline"));
    }
    auto& registry = StyleRegistry::instance();
    return registry.resolve_style_pack(binding.style_name);
}

Result<void> select_style_pack(const std::string& name, const json& overrides) {
    auto& registry = StyleRegistry::instance();
    auto effective = registry.effective_style_pack(name, overrides);
    if (!effective)
        return std::unexpected(effective.error());

    auto& binding = PMLContext::current().asset_binding;
    binding.style_name = effective->name;
    binding.effective_pack = std::make_shared<StylePack>(std::move(*effective));
    registry.project_style(*binding.effective_pack);
    return {};
}

Result<void> begin_asset_binding(const std::string& asset_id, const std::string& variant_id,
                                 std::int64_t seed, const std::string& style_name,
                                 const json& overrides, int width, int height) {
    if (seed < 0) {
        return std::unexpected(schema_error(
            "", "asset seed must be >= 0 (got " + std::to_string(seed) + ")"));
    }
    auto& registry = StyleRegistry::instance();
    auto effective = registry.effective_style_pack(style_name, overrides);
    if (!effective)
        return std::unexpected(effective.error());

    auto& binding = PMLContext::current().asset_binding;
    binding.active = true;
    binding.style_name = effective->name;
    binding.asset_id = asset_id;
    binding.variant_id = variant_id;
    binding.seed = seed;
    binding.width = width;
    binding.height = height;
    binding.effective_pack = std::make_shared<StylePack>(std::move(*effective));
    registry.project_style(*binding.effective_pack);
    return {};
}

void end_asset_binding() {
    PMLContext::current().asset_binding = AssetBinding{};
    PaletteManager::instance().set_active(nullptr);
}

const AssetBinding& current_asset_binding() {
    return PMLContext::current().asset_binding;
}

// ==========================================================================================================================================================================================================================================═
// Deterministic randomness
// ==========================================================================================================================================================================================================================================═

std::uint64_t asset_hash64(const AssetBinding& binding, std::string_view salt) {
    std::uint64_t h = 14695981039346656037ULL;
    auto mix = [&h](std::string_view bytes) {
        for (unsigned char c : bytes) {
            h ^= static_cast<std::uint64_t>(c);
            h *= 1099511628211ULL;
        }
    };
    mix(std::string_view("pml.rand/1\0", 11));
    mix(binding.asset_id);
    mix(std::string_view("\0", 1));
    mix(binding.variant_id);
    mix(std::string_view("\0", 1));
    mix(binding.style_name);
    mix(std::string_view("\0", 1));
    mix(std::to_string(binding.seed));
    mix(std::string_view("\0", 1));
    mix(salt);
    return h;
}

double asset_rand_for(const AssetBinding& binding, std::string_view salt) {
    const std::uint64_t h = asset_hash64(binding, salt);
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
}

std::int64_t asset_rand_int_for(const AssetBinding& binding, std::string_view salt, std::int64_t n) {
    const std::uint64_t h = asset_hash64(binding, salt);
    return static_cast<std::int64_t>(h % static_cast<std::uint64_t>(n));
}

double asset_rand(std::string_view salt) {
    return asset_rand_for(current_asset_binding(), salt);
}

std::int64_t asset_rand_int(std::string_view salt, std::int64_t n) {
    return asset_rand_int_for(current_asset_binding(), salt, n);
}

// ==========================================================================================================================================================================================================================================═
// Builtins
// ==========================================================================================================================================================================================================================================═

void register_style_tokens(std::shared_ptr<Environment> env) {
    if (!env)
        return;

    // ---- (style-token "path") → token value ------------------------------------------------------
    def_builtin(env, "style-token",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto path = arg_to_string(args[0]);
                    if (!path)
                        return std::unexpected(type_error("style-token: argument must be a string token path"));
                    auto pack = current_style_pack();
                    if (!pack)
                        return std::unexpected(pack.error());
                    auto tok = pack->token(*path);
                    if (!tok)
                        return std::unexpected(tok.error());
                    return json_token_to_value(*tok);
                });

    // ---- (palette-role "name") → hex color ----------------------------------------------------------
    def_builtin(env, "palette-role",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto role = arg_to_string(args[0]);
                    if (!role)
                        return std::unexpected(type_error("palette-role: argument must be a string role name"));
                    auto pack = current_style_pack();
                    if (!pack)
                        return std::unexpected(pack.error());
                    auto color = pack->palette_role(*role);
                    if (!color)
                        return std::unexpected(color.error());
                    return Value(*color);
                });

    // ---- (palette-ramp "name") → list of hex colors ---------------------------------------------
    def_builtin(env, "palette-ramp",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto ramp = arg_to_string(args[0]);
                    if (!ramp)
                        return std::unexpected(type_error("palette-ramp: argument must be a string ramp name"));
                    auto pack = current_style_pack();
                    if (!pack)
                        return std::unexpected(pack.error());
                    auto stops = pack->palette_ramp(*ramp);
                    if (!stops)
                        return std::unexpected(stops.error());
                    std::vector<Value> values;
                    values.reserve(stops->size());
                    for (const auto& stop : *stops)
                        values.emplace_back(stop);
                    return make_list_value(std::move(values));
                });

    // ---- (style-name) → active style name ----------------------------------------------------------
    def_builtin(env, "style-name",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (!args.empty())
                        return std::unexpected(arity_error(SourceLocation{}, 0, static_cast<int>(args.size())));
                    return Value(current_asset_binding().style_name);
                });

    // ---- (asset-id) → current asset id (with variant suffix where applicable) -------------
    def_builtin(env, "asset-id",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (!args.empty())
                        return std::unexpected(arity_error(SourceLocation{}, 0, static_cast<int>(args.size())));
                    return Value(current_asset_binding().display_id());
                });

    // ---- (asset-seed) → effective integer seed ----------------------------------------------------
    def_builtin(env, "asset-seed",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (!args.empty())
                        return std::unexpected(arity_error(SourceLocation{}, 0, static_cast<int>(args.size())));
                    return Value(current_asset_binding().seed);
                });

    // ---- (asset-width) / (asset-height) → resolved output size (0 if unset) ---------------------
    def_builtin(env, "asset-width",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (!args.empty())
                        return std::unexpected(arity_error(SourceLocation{}, 0, static_cast<int>(args.size())));
                    return Value(static_cast<std::int64_t>(current_asset_binding().width));
                });
    def_builtin(env, "asset-height",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (!args.empty())
                        return std::unexpected(arity_error(SourceLocation{}, 0, static_cast<int>(args.size())));
                    return Value(static_cast<std::int64_t>(current_asset_binding().height));
                });

    // ---- (asset-rand "salt") → deterministic double in [0, 1) -----------------------------------
    def_builtin(env, "asset-rand",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto salt = arg_to_string(args[0]);
                    if (!salt)
                        return std::unexpected(type_error("asset-rand: salt must be a string"));
                    return Value(asset_rand_for(current_asset_binding(), *salt));
                });

    // ---- (asset-rand-int "salt" n) → deterministic integer in [0, n) ---------------------------
    def_builtin(env, "asset-rand-int",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 2)
                        return std::unexpected(arity_error(SourceLocation{}, 2, static_cast<int>(args.size())));
                    auto salt = arg_to_string(args[0]);
                    if (!salt)
                        return std::unexpected(type_error("asset-rand-int: salt must be a string"));
                    if (!args[1].is_int())
                        return std::unexpected(type_error("asset-rand-int: n must be an integer"));
                    const std::int64_t n = args[1].int_val();
                    if (n <= 0)
                        return std::unexpected(general_error(
                            "asset-rand-int: n must be > 0 (got " + std::to_string(n) + ")"));
                    return Value(asset_rand_int_for(current_asset_binding(), *salt, n));
                });

    // ---- (load-style-pack path) → pack name --------------------------------------------------------
    // M1 helper: loads a pml.style/1 JSON file relative to the current source dir.
    def_builtin(env, "load-style-pack",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto path = arg_to_string(args[0]);
                    if (!path)
                        return std::unexpected(type_error("load-style-pack: path must be a string"));
                    std::filesystem::path resolved(*path);
                    if (resolved.is_relative()) {
                        const auto& src_dir = PMLContext::current().source_dir;
                        if (!src_dir.empty())
                            resolved = std::filesystem::path(src_dir) / resolved;
                    }
                    auto& registry = StyleRegistry::instance();
                    auto name = registry.load_style_pack_file(resolved.string());
                    if (!name)
                        return std::unexpected(name.error());
                    return Value(*name);
                });

    // ---- (use-style-pack name) → nil --------------------------------------------------------------
    // M1 helper: activates a loaded style pack (projects it into the legacy registries).
    def_builtin(env, "use-style-pack",
                [](const std::vector<Value>& args, Environment&) -> Result<Value> {
                    if (args.size() != 1)
                        return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
                    auto name = arg_to_string(args[0]);
                    if (!name)
                        return std::unexpected(type_error("use-style-pack: name must be a string"));
                    auto r = select_style_pack(*name);
                    if (!r)
                        return std::unexpected(r.error());
                    return make_nil_value();
                });
}

} // namespace pml