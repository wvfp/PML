#pragma once

// ==========================================================================================================================================================================================================================================═
// PML GraphicObject — Immutable scene-graph element
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Value-semantic struct representing any primitive shape (circle, rect, text,
// group, etc.). All "mutating" methods return a new instance, enabling safe
// animation interpolation.
// ==========================================================================================================================================================================================================================================═

#include "../layer/blend_mode.h"
#include "gradient.h"
#include "params.h"
#include "transform.h"
#include "graphics_types.h"
#include "pml/core/source_span.h"

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace pml {

/// Shape type for GraphicObject — replaces string-based type dispatch.
enum class ShapeType : uint8_t {
    Circle,
    Rect,
    Ellipse,
    Line,
    Polygon,
    Path,
    Text,
    Image,
    Group,
    Mesh3D,
    RoughCircle,
    RoughRect,
    RoughEllipse,
    RoughLine,
    RoughPolygon,
    RoughPath,
};

/// Whether a ShapeType is a rough variant.
inline constexpr bool is_rough(ShapeType t) noexcept {
    return t >= ShapeType::RoughCircle;
}

/// Strip the rough prefix to get the base shape.
inline constexpr ShapeType base_shape(ShapeType t) noexcept {
    if (is_rough(t)) {
        return static_cast<ShapeType>(static_cast<uint8_t>(t) - static_cast<uint8_t>(ShapeType::RoughCircle));
    }
    return t;
}

struct GraphicObject;

/// Persistent (copy-on-write) collection of child GraphicObjects.
///
/// Copies share the underlying immutable vector O(1); mutating helpers
/// (`push_back`, `reserve`, `mutable_vector`) detach first.  This lets
/// `GraphicObject` copies share subtrees while keeping value semantics.
class GraphicChildren {
public:
    using Vector = std::vector<GraphicObject>;

    GraphicChildren();
    GraphicChildren(Vector children);
    GraphicChildren(std::initializer_list<GraphicObject> children);
    GraphicChildren(const GraphicChildren&) = default;
    GraphicChildren(GraphicChildren&&) noexcept = default;
    GraphicChildren& operator=(const GraphicChildren&) = default;
    GraphicChildren& operator=(GraphicChildren&&) noexcept = default;
    ~GraphicChildren();

    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] size_t size() const noexcept;
    [[nodiscard]] const GraphicObject& operator[](size_t index) const noexcept;
    [[nodiscard]] const GraphicObject& at(size_t index) const;
    [[nodiscard]] const GraphicObject* data() const noexcept;
    [[nodiscard]] const GraphicObject* begin() const noexcept;
    [[nodiscard]] const GraphicObject* end() const noexcept;

    /// Read-only view of the underlying child vector (static empty when null).
    [[nodiscard]] const Vector& vector() const noexcept;

    /// True when both collections reference the same shared vector storage.
    [[nodiscard]] bool shares_with(const GraphicChildren& other) const noexcept {
        return storage_ == other.storage_;
    }

    /// Detach from any shared storage and return a mutable vector reference.
    Vector& mutable_vector();

    // Copy-on-write mutation helpers.
    void reserve(size_t count);
    void push_back(const GraphicObject& child);
    void push_back(GraphicObject&& child);

private:
    std::shared_ptr<const Vector> storage_;

    void detach();
};

/// An immutable graphic element in the PML scene graph.
///
/// All primitives (circle, rect, etc.) produce GraphicObjects.  Modification
/// returns new objects, enabling safe sharing and animation tweening.
///
/// Shape-specific properties live in the string-keyed @p params map;
/// fill, stroke, and transform are first-class members for fast access.
/// Children enable hierarchical composition (groups, character parts).
struct GraphicObject {
    /// The kind of shape (circle, rect, ellipse, line, polygon, path, text, image, group, etc.).
    ShapeType shape_type{ShapeType::Group};

    /// Shape-specific parameters (radius, width/height, text content, etc.).
    Params params;

    /// Fill color string (e.g. "#ff0000", "transparent", or nullopt for none).
    std::optional<std::string> fill;

    /// Gradient fill descriptor (takes precedence over fill when set).
    std::optional<Gradient> fill_gradient;

    /// Stroke color string (e.g. "#000000", or nullopt for none).
    std::optional<std::string> stroke;

    /// Stroke width in pixels.
    double stroke_width{1.0};

    /// Blend mode for compositing this shape (nullopt = Normal / SrcOver).
    std::optional<BlendMode> blend_mode;

    /// Stroke alignment relative to the shape boundary.
    /// "center" (default), "inside", or "outside".
    std::string stroke_align{"center"};

    /// Opacity multiplier 0.0–1.0 (1.0 = fully opaque).
    double opacity{1.0};

    /// Local affine transform applied before rendering (defined in
    /// `pml/graphics/transform.h`).
    AffineTransform transform;

    /// Child objects (for groups, composite characters, etc.).
    GraphicChildren children;

    /// Arbitrary metadata keyed by string (used by sprites, animation, etc.).
    std::unordered_map<std::string, Value> metadata;

    /// Monotonically increasing unique identifier (auto-generated).
    /// Default-constructed objects use id == 0 (reserved, never issued).
    uint64_t id{};

    /// Source range that created this object (empty when unavailable).
    /// Preserved across copies and immutable-style wrappers; new objects
    /// created by builtins receive the call-site span.
    SourceSpan source{};

    // ---- Constructors ----------------------------------------------------------------------------------------------------─

    GraphicObject() = default;
    GraphicObject(
        ShapeType shape_type_,
        Params params_ = {},
        std::optional<std::string> fill_ = std::nullopt,
        std::optional<std::string> stroke_ = std::nullopt,
        double stroke_width_ = 1.0,
        AffineTransform transform_ = AffineTransform::identity(),
        GraphicChildren children_ = {},
        std::unordered_map<std::string, Value> metadata_ = {}
    );

    // ---- Immutable "mutators" — each returns a new copy ----------------------------─

    /// Return a copy with a new transform applied.
    [[nodiscard]] GraphicObject with_transform(AffineTransform t) const;

    /// Return a copy with updated fill color.
    [[nodiscard]] GraphicObject with_fill(std::string color) const;

    /// Return a copy with updated gradient fill.
    [[nodiscard]] GraphicObject with_fill_gradient(Gradient g) const;

    /// Return a copy with updated stroke color.
    [[nodiscard]] GraphicObject with_stroke(std::string color) const;

    /// Return a copy with one param entry added / updated.
    [[nodiscard]] GraphicObject with_param(const std::string& key, Value value) const;
    [[nodiscard]] GraphicObject with_param(ParamKey key, Value value) const;

    /// Return a copy sharing this object's other fields with new children.
    [[nodiscard]] GraphicObject with_children(GraphicChildren new_children) const;

    /// Return a copy with one child appended (detaches only if shared).
    [[nodiscard]] GraphicObject with_child(GraphicObject child) const;

    /// Return a copy carrying the given source span (used by the evaluator).
    [[nodiscard]] GraphicObject with_source(SourceSpan span) const;

    // ---- Debugging --------------------------------------------------------------------------------------------------------─

    friend std::ostream& operator<<(std::ostream& os, const GraphicObject& obj);
};

}  // namespace pml
