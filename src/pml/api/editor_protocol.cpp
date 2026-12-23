// ==========================================================================================================================================================================================================================================═
// PML Editor Protocol — serialization implementation
// ==============================================================================================================================================================================================================================================═

#include "pml/api/editor_protocol.h"

#include "pml/api/context.h"
#include "pml/animation/timeline.h"
#include "pml/core/source_manager.h"
#include "pml/graphics/canvas.h"
#include "pml/graphics/objects.h"
#include "pml/layer/blend_mode.h"
#include "pml/layer/composition.h"
#include "pml/layer/layer.h"

#include <format>
#include <utility>

namespace pml {

namespace {

const SourceManager& sources_of(const PMLContext& context) {
    static const SourceManager empty_sources;
    return context.source_manager ? *context.source_manager : empty_sources;
}

nlohmann::json transform_to_json(const AffineTransform& t) {
    return nlohmann::json::array({t.a, t.b, t.c, t.d, t.e, t.f});
}

const char* gradient_type_name(GradientType type) {
    switch (type) {
        case GradientType::Linear: return "linear";
        case GradientType::Radial: return "radial";
        case GradientType::Sweep:  return "sweep";
    }
    return "linear";
}

nlohmann::json gradient_to_json(const Gradient& g) {
    nlohmann::json j;
    j["type"] = gradient_type_name(g.type);
    j["tile_mode"] = g.tile_mode;
    j["x1"] = g.x1;
    j["y1"] = g.y1;
    j["x2"] = g.x2;
    j["y2"] = g.y2;
    j["cx"] = g.cx;
    j["cy"] = g.cy;
    j["r"] = g.r;
    j["start_angle"] = g.start_angle;
    j["end_angle"] = g.end_angle;
    nlohmann::json stops = nlohmann::json::array();
    for (const auto& stop : g.stops) {
        stops.push_back({{"position", stop.position}, {"color", stop.color}});
    }
    j["stops"] = std::move(stops);
    return j;
}

nlohmann::json opaque_value_json(const Value& value) {
    nlohmann::json j;
    j["$type"] = "opaque";
    j["summary"] = value_to_string(value);
    return j;
}

nlohmann::json value_to_editor_json_impl(const Value& value, int depth) {
    if (depth > 32) {
        return {{"$type", "truncated"}};
    }
    if (is_nil(value)) {
        return nullptr;
    }
    if (is_bool(value)) {
        return value.bool_val();
    }
    if (is_integer(value)) {
        return value.int_val();
    }
    if (is_float(value)) {
        return value.double_val();
    }
    if (const auto* s = value.as_string()) {
        return *s;
    }
    if (const auto* sym = value.as_symbol()) {
        return {{"$type", "symbol"}, {"value", sym->name}};
    }
    if (const auto* kw = value.as_keyword()) {
        return {{"$type", "keyword"}, {"value", kw->name}};
    }
    if (const auto* lst = value.as_list()) {
        nlohmann::json arr = nlohmann::json::array();
        if (lst && *lst) {
            for (const auto& elem : (*lst)->elements) {
                arr.push_back(value_to_editor_json_impl(elem, depth + 1));
            }
        }
        return arr;
    }
    if (const auto* vec = value.as_vector()) {
        nlohmann::json arr = nlohmann::json::array();
        if (vec && *vec) {
            for (const auto& elem : (*vec)->elements) {
                arr.push_back(value_to_editor_json_impl(elem, depth + 1));
            }
        }
        return arr;
    }
    if (const auto* hash = value.as_hash()) {
        nlohmann::json obj = nlohmann::json::object();
        if (hash && *hash) {
            for (const auto& [key, val] : (*hash)->data) {
                obj[key] = value_to_editor_json_impl(val, depth + 1);
            }
        }
        return obj;
    }
    if (const auto* go = value.as_graphic_object()) {
        if (!go || !*go) {
            return {{"$type", "graphic-object"}, {"id", ""}};
        }
        return {{"$type", "graphic-object"},
                {"id", std::to_string((*go)->id)},
                {"shape", to_string((*go)->shape_type)}};
    }
    if (value.is_canvas()) {
        return {{"$type", "canvas"}};
    }
    if (value.is_timeline()) {
        return {{"$type", "timeline"}};
    }
    if (value.is_layer()) {
        return {{"$type", "layer"}};
    }
    if (value.is_composition()) {
        return {{"$type", "composition"}};
    }
    return opaque_value_json(value);
}

nlohmann::json path_child(const std::string& path, size_t index) {
    return path + "/" + std::to_string(index);
}

}  // namespace

nlohmann::json source_span_to_json(const SourceSpan& span, const SourceManager& sources) {
    if (!span.valid()) {
        return nullptr;
    }
    nlohmann::json j;
    j["file"] = sources.filename_for(span.file_id);
    j["start"] = {{"line", span.start_line}, {"column", span.start_column}};
    j["end"] = {{"line", span.end_line}, {"column", span.end_column}};
    return j;
}

nlohmann::json value_to_editor_json(const Value& value) {
    return value_to_editor_json_impl(value, 0);
}

nlohmann::json graphic_object_to_json(const GraphicObject& object,
                                      const SourceManager& sources,
                                      const std::string& path) {
    nlohmann::json j;
    j["id"] = std::to_string(object.id);
    j["path"] = path;
    j["shape"] = to_string(object.shape_type);
    j["source"] = source_span_to_json(object.source, sources);
    j["fill"] = object.fill.has_value() ? nlohmann::json(*object.fill) : nlohmann::json(nullptr);
    j["fill_gradient"] = object.fill_gradient.has_value()
        ? gradient_to_json(*object.fill_gradient)
        : nlohmann::json(nullptr);
    j["stroke"] = object.stroke.has_value() ? nlohmann::json(*object.stroke) : nlohmann::json(nullptr);
    j["stroke_width"] = object.stroke_width;
    j["stroke_align"] = object.stroke_align;
    j["opacity"] = object.opacity;
    j["blend_mode"] = blend_mode_to_keyword(object.blend_mode.value_or(BlendMode::Normal));
    j["transform"] = transform_to_json(object.transform);

    nlohmann::json params = nlohmann::json::object();
    for (const auto& entry : object.params) {
        const char* key = param_key_to_string(entry.first);
        if (!key || key[0] == '\0') {
            continue;
        }
        params[key] = value_to_editor_json_impl(entry.second, 0);
    }
    j["params"] = std::move(params);

    nlohmann::json metadata = nlohmann::json::object();
    for (const auto& [key, value] : object.metadata) {
        metadata[key] = value_to_editor_json_impl(value, 0);
    }
    j["metadata"] = std::move(metadata);

    nlohmann::json children = nlohmann::json::array();
    for (size_t i = 0; i < object.children.size(); ++i) {
        children.push_back(
            graphic_object_to_json(object.children[i], sources, path_child(path, i)));
    }
    j["children"] = std::move(children);
    return j;
}

nlohmann::json canvas_to_json(const Canvas& canvas, const SourceManager& sources) {
    nlohmann::json j;
    j["kind"] = "canvas";
    j["width"] = canvas.width;
    j["height"] = canvas.height;
    j["background"] = canvas.bg_color;
    j["anchor"] = canvas.anchor;
    j["padding"] = canvas.padding;
    j["is_sprite"] = canvas.is_sprite;
    nlohmann::json nodes = nlohmann::json::array();
    for (size_t i = 0; i < canvas.objects.size(); ++i) {
        nodes.push_back(graphic_object_to_json(canvas.objects[i], sources, std::to_string(i)));
    }
    j["nodes"] = std::move(nodes);
    return j;
}

nlohmann::json layer_to_json(const Layer& layer,
                             const SourceManager& sources,
                             const std::string& path) {
    const LayerProperties& props = layer.properties();
    nlohmann::json j;
    j["path"] = path;
    j["kind"] = layer.is_group() ? "group" : "leaf";
    j["name"] = props.name;
    j["transform"] = props.transform.has_value()
        ? transform_to_json(*props.transform)
        : nlohmann::json(nullptr);
    j["offset"] = {{"x", props.offset.x}, {"y", props.offset.y}};
    j["anchor"] = anchor_to_keyword(props.anchor);
    j["opacity"] = props.opacity;
    j["blend_mode"] = blend_mode_to_keyword(props.blend);
    j["visible"] = props.visible;
    j["locked"] = props.locked;
    j["filter_count"] = props.filters.size();
    j["mask"] = props.mask.has_value()
        ? graphic_object_to_json(*props.mask, sources, path + "/mask")
        : nlohmann::json(nullptr);

    if (layer.is_group()) {
        nlohmann::json children = nlohmann::json::array();
        for (size_t i = 0; i < layer.children().size(); ++i) {
            const auto& child = layer.children()[i];
            if (child) {
                children.push_back(layer_to_json(*child, sources, path_child(path, i)));
            }
        }
        j["children"] = std::move(children);
        j["leaf"] = nullptr;
    } else {
        const auto& leaf = layer.leaf();
        j["leaf"] = leaf ? graphic_object_to_json(*leaf, sources, path + "/leaf")
                         : nlohmann::json(nullptr);
        j["children"] = nlohmann::json::array();
    }
    return j;
}

nlohmann::json composition_to_json(const Composition& composition,
                                   const SourceManager& sources) {
    nlohmann::json j;
    j["name"] = composition.name();
    const Size2D size = composition.canvas_size();
    j["width"] = size.width;
    j["height"] = size.height;
    j["fps"] = composition.fps();
    j["background_rgba"] = composition.background().rgba;
    nlohmann::json layers = nlohmann::json::array();
    const auto& comp_layers = composition.layers();
    for (size_t i = 0; i < comp_layers.size(); ++i) {
        if (comp_layers[i]) {
            layers.push_back(layer_to_json(*comp_layers[i], sources, std::to_string(i)));
        }
    }
    j["layers"] = std::move(layers);
    return j;
}

nlohmann::json timeline_to_json(const Timeline* timeline) {
    nlohmann::json j;
    if (!timeline) {
        j["duration"] = 0.0;
        j["state"] = "idle";
        j["current_time"] = 0.0;
        j["animation_count"] = 0;
        j["uniform_animation_count"] = 0;
        return j;
    }
    j["duration"] = timeline->get_total_duration();
    j["state"] = timeline_state_to_string(timeline->state);
    j["current_time"] = timeline->current_time;
    j["animation_count"] = timeline->animations.size();
    j["uniform_animation_count"] = timeline->uniform_animations.size();
    return j;
}

nlohmann::json scene_snapshot_to_json(const PMLContext& context, bool include_scene) {
    const SourceManager& sources = sources_of(context);
    nlohmann::json j;
    if (include_scene && context.current_canvas) {
        j["scene"] = canvas_to_json(*context.current_canvas, sources);
    } else {
        j["scene"] = nullptr;
    }
    nlohmann::json comps = nlohmann::json::array();
    for (const auto& comp : context.compositions) {
        if (comp) {
            comps.push_back(composition_to_json(*comp, sources));
        }
    }
    j["compositions"] = std::move(comps);
    j["timeline"] = timeline_to_json(context.timeline.get());
    return j;
}

nlohmann::json diagnostics_from_error_json(const nlohmann::json& error) {
    nlohmann::json out = nlohmann::json::array();
    if (error.is_null()) {
        return out;
    }
    if (!error.is_object()) {
        out.push_back({{"severity", "error"},
                       {"type", "PMLGeneralError"},
                       {"message", error.dump()}});
        return out;
    }
    if (error.contains("details") && error["details"].is_array()
        && !error["details"].empty()) {
        for (const auto& detail : error["details"]) {
            auto sub = diagnostics_from_error_json(detail);
            for (auto& entry : sub) {
                out.push_back(std::move(entry));
            }
        }
        return out;
    }
    nlohmann::json diag = error;
    diag["severity"] = "error";
    if (!diag.contains("type")) {
        diag["type"] = "PMLGeneralError";
    }
    if (!diag.contains("message")) {
        diag["message"] = "";
    }
    out.push_back(std::move(diag));
    return out;
}

}  // namespace pml
