#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Editor Protocol — versioned JSON scene/property serialization
// ==========================================================================================================================================================================================================================================═
//
// Provides a stable, editor-facing JSON view of a rendered PML scene:
//   * Source ranges for nodes (file + 1-based, half-open start/end)
//   * GraphicObject tree with shape/fill/stroke/transform/params/children
//   * Canvas, composition/layer tree and timeline summaries
//   * Diagnostics derived from the shared error JSON model
//
// The schema is documented in docs/EDITOR_PROTOCOL.md.
// ==========================================================================================================================================================================================================================================═

#include "pml/core/source_span.h"
#include "pml/core/types.h"

#include <nlohmann/json.hpp>
#include <string>

namespace pml {

class Composition;
class GraphicObject;
class Layer;
class SourceManager;
class Timeline;
struct Canvas;
class PMLContext;

inline constexpr const char* kEditorProtocol = "pml.editor/1";

/// Serialize a SourceSpan to:
///   {"file": "...", "start": {"line": L, "column": C}, "end": {...}}
/// Returns null when the span is invalid.
[[nodiscard]] nlohmann::json
source_span_to_json(const SourceSpan& span, const SourceManager& sources);

/// Serialize a runtime Value into a JSON-safe, type-tagged representation.
/// Scalars map directly; lists/vectors/hashes map to arrays/objects; symbols
/// and opaque runtime objects use a {"$type": ...} wrapper.
[[nodiscard]] nlohmann::json value_to_editor_json(const Value& value);

/// Serialize a GraphicObject tree. @p path is a stable preorder address
/// (root: "0", children: "0/0", "0/1", ...).
[[nodiscard]] nlohmann::json
graphic_object_to_json(const GraphicObject& object,
                       const SourceManager& sources,
                       const std::string& path = "0");

/// Serialize the current canvas (width/height/background + nodes).
[[nodiscard]] nlohmann::json
canvas_to_json(const Canvas& canvas, const SourceManager& sources);

/// Serialize a layer tree (properties + leaf GraphicObject or child layers).
[[nodiscard]] nlohmann::json
layer_to_json(const Layer& layer,
              const SourceManager& sources,
              const std::string& path = "0");

/// Serialize a composition (size, fps, background, layers).
[[nodiscard]] nlohmann::json
composition_to_json(const Composition& composition,
                    const SourceManager& sources);

/// Serialize a timeline summary.
[[nodiscard]] nlohmann::json timeline_to_json(const Timeline* timeline);

/// Snapshot the current runtime scene:
///   {"scene": canvas|null, "compositions": [...], "timeline": {...}}
[[nodiscard]] nlohmann::json
scene_snapshot_to_json(const PMLContext& context, bool include_scene = true);

/// Add "severity": "error" to an error JSON object (shared error model).
/// If the error is an aggregate with "details", the details are expanded.
[[nodiscard]] nlohmann::json
diagnostics_from_error_json(const nlohmann::json& error);

}  // namespace pml
