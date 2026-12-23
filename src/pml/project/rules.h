#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Project Rule Engine — M4
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Post-render quality rules for project assets. Every rule reads only the
// already-rendered RGBA8 frames plus the resolved style pack and metadata, so
// the engine is pure and testable without a backend.
//
// Rule ids are stable and use the category prefix:
//   image.coverage        silhouette too small / fills the whole canvas
//   image.grounding       props & characters not standing on their pivot line
//   image.seam            tiles whose wrapped edges do not line up
//   image.anti_alias      blended pixels although shape.antiAlias is false
//   animation.duration    non-positive frame duration
//   animation.duplicate   two consecutive frames are pixel identical
//   animation.loop        loop seam between last and first frame
//   animation.jitter      bounds centre jumps between consecutive frames
//   metadata.pivot        pivot outside the 0..1 unit square
//   metadata.collision    collision box empty / outside the frame
//   metadata.frame_name   duplicate frame names inside one asset
//   metadata.frame_size   frame size differs from the declared asset size
//
// Diagnostics keep the unified shape from docs/PROJECT_FORMAT.md: severity,
// code, rule, message, hint (+ asset id). `code` mirrors the rule id so agents
// can match either field.
// ==========================================================================================================================================================================================================================================═

#include "pml/project/project.h"
#include "pml/sprites/style_pack.h"

#include <cstdint>
#include <string>
#include <vector>

namespace pml {

struct RuleCollisionBox {
    std::string name;
    double x = 0, y = 0, w = 0, h = 0;
};

/// One rendered frame as seen by the rules. `rgba` may be null when the caller
/// only wants metadata rules (cached entries).
struct RuleFrame {
    int index = 0;
    int width = 0;
    int height = 0;
    const std::uint8_t* rgba = nullptr;
    std::string path;
    std::string name;
    std::string state;
    std::string direction;
    double duration = 100.0;
    std::string sha256;
};

/// Asset-level facts the rules need, independent of the render backend.
struct RuleAsset {
    std::string asset_id;    ///< resolved id, e.g. "icons/potion__red"
    std::string display_id;  ///< manifest id, e.g. "icons/potion"
    std::string family;      ///< "icons" / "props" / "tiles" / "ui" / "characters" / "vfx"
    std::string template_name;
    std::string style_name;
    std::string file;        ///< template metadata path, used for diagnostics
    int width = 0;
    int height = 0;
    double pivot_x = 0.5;
    double pivot_y = 0.5;
    bool loop = true;
    std::vector<RuleCollisionBox> collision;
};

struct RuleSettings {
    bool image = true;
    bool animation = true;
    bool metadata = true;
    double min_coverage = 0.015;   ///< below this the sprite is (almost) empty
    double max_coverage = 0.97;    ///< above this it fills the canvas (skipped for tiles)
    double seam_factor = 3.0;      ///< wrapped edge diff vs interior diff multiple
    int seam_tolerance = 8;        ///< absolute channel slack for the seam rule
    double loop_diff_ratio = 0.12; ///< fraction of differing pixels tolerated on the loop seam
    int jitter_px = 6;             ///< bounds-centre jump that counts as jitter
    double grounding_px = 4.0;     ///< allowed distance from the pivot baseline
};

/// Run every enabled rule group over one asset. Frames must be ordered by
/// index. Diagnostics already carry `asset` and `file`; the caller only appends.
[[nodiscard]] std::vector<ProjectDiagnostic> run_asset_rules(const RuleAsset& asset,
                                                            const std::vector<RuleFrame>& frames,
                                                            const StylePack& style,
                                                            const RuleSettings& settings);

/// Coverage of non-transparent pixels (alpha >= 16) in 0..1, or -1 when the
/// buffer is unusable. Exposed for tests.
[[nodiscard]] double frame_coverage(const std::uint8_t* rgba, int width, int height);

} // namespace pml