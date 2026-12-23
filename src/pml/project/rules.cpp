#include "pml/project/rules.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <set>
#include <string>

namespace pml {
namespace {

struct Bounds {
    int min_x = 0, min_y = 0, max_x = -1, max_y = -1;
    bool any = false;
};

Bounds frame_bounds(const std::uint8_t* rgba, int w, int h) {
    Bounds b;
    if (!rgba || w <= 0 || h <= 0) return b;
    int min_x = w, min_y = h, max_x = -1, max_y = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (rgba[(static_cast<std::size_t>(y) * w + x) * 4 + 3] == 0) continue;
            min_x = std::min(min_x, x);
            max_x = std::max(max_x, x);
            min_y = std::min(min_y, y);
            max_y = std::max(max_y, y);
        }
    }
    if (max_x < 0) return b;
    b.min_x = min_x; b.min_y = min_y; b.max_x = max_x; b.max_y = max_y;
    b.any = true;
    return b;
}

ProjectDiagnostic make_diag(const RuleAsset& asset, const char* severity, const char* code,
                            const std::string& message, const std::string& hint) {
    ProjectDiagnostic d;
    d.severity = severity;
    d.code = code;
    d.rule = code;
    d.message = "asset '" + asset.display_id + "': " + message;
    d.hint = hint;
    d.asset_id = asset.asset_id.empty() ? asset.display_id : asset.asset_id;
    d.file = asset.file;
    return d;
}

double pixel_luma(const std::uint8_t* p) {
    return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
}

/// Mean absolute luma difference between two neighbouring columns/rows.
double mean_pair_diff(const std::uint8_t* rgba, int w, int h, bool vertical, int a, int b,
                      int from, int to) {
    double sum = 0.0;
    int count = 0;
    for (int i = from; i < to; ++i) {
        const std::size_t ia = vertical ? (static_cast<std::size_t>(i) * w + a) * 4
                                        : (static_cast<std::size_t>(a) * w + i) * 4;
        const std::size_t ib = vertical ? (static_cast<std::size_t>(i) * w + b) * 4
                                        : (static_cast<std::size_t>(b) * w + i) * 4;
        if (rgba[ia + 3] == 0 || rgba[ib + 3] == 0) continue;
        sum += std::abs(pixel_luma(rgba + ia) - pixel_luma(rgba + ib));
        ++count;
    }
    return count > 0 ? sum / count : 0.0;
}

std::string pct(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f%%", v * 100.0);
    return buf;
}

/// Fraction of pixels (over the union of opaque pixels) that differ by more
/// than `threshold` in any channel.
double frame_diff_ratio(const RuleFrame& a, const RuleFrame& b, int threshold = 8) {
    if (!a.rgba || !b.rgba || a.width != b.width || a.height != b.height) return 0.0;
    const std::size_t n = static_cast<std::size_t>(a.width) * static_cast<std::size_t>(a.height);
    std::size_t considered = 0, differing = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const std::uint8_t* pa = a.rgba + i * 4;
        const std::uint8_t* pb = b.rgba + i * 4;
        if (pa[3] == 0 && pb[3] == 0) continue;
        ++considered;
        const int da = std::abs(static_cast<int>(pa[0]) - static_cast<int>(pb[0]));
        const int db = std::abs(static_cast<int>(pa[1]) - static_cast<int>(pb[1]));
        const int dc = std::abs(static_cast<int>(pa[2]) - static_cast<int>(pb[2]));
        const int dalpha = std::abs(static_cast<int>(pa[3]) - static_cast<int>(pb[3]));
        if (std::max({da, db, dc, dalpha}) > threshold) ++differing;
    }
    return considered > 0 ? static_cast<double>(differing) / static_cast<double>(considered) : 0.0;
}

bool is_grounded_family(const std::string& family) {
    return family == "props" || family == "characters";
}

void check_image_rules(const RuleAsset& asset, const std::vector<RuleFrame>& frames,
                       const StylePack& style, const RuleSettings& s,
                       std::vector<ProjectDiagnostic>& out) {
    for (const auto& f : frames) {
        if (!f.rgba || f.width <= 0 || f.height <= 0) continue;
        const std::string where = frames.size() > 1 ? " frame " + std::to_string(f.index) : "";
        const Bounds b = frame_bounds(f.rgba, f.width, f.height);

        if (!b.any) continue; // empty frames are reported by asset.alpha.empty

        // --- coverage ---
        const double cov = frame_coverage(f.rgba, f.width, f.height);
        if (cov >= 0.0) {
            if (cov < s.min_coverage) {
                out.push_back(make_diag(asset, "warning", "image.coverage",
                                        "silhouette covers only " + pct(cov) + " of the canvas" + where,
                                        "Check that the template actually draws inside the frame; "
                                        "a nearly empty frame usually means a missed branch"));
            } else if (cov > s.max_coverage && asset.family != "tiles") {
                out.push_back(make_diag(asset, "warning", "image.coverage",
                                        "silhouette covers " + pct(cov) + " of the canvas" + where,
                                        "Sprite assets normally keep transparent padding; "
                                        "only tiles are expected to fill the canvas"));
            }
        }

        // --- grounding: props and characters sit on their pivot baseline ---
        if (is_grounded_family(asset.family) && asset.height > 0) {
            const double baseline = asset.pivot_y * asset.height;
            const double bottom = b.max_y + 1;
            const double delta = baseline - bottom;
            if (std::abs(delta) > s.grounding_px) {
                char buf[160];
                std::snprintf(buf, sizeof(buf),
                              "artwork bottom is %.1fpx %s the pivot baseline (y=%.1f)",
                              std::abs(delta), delta > 0 ? "above" : "below", baseline);
                out.push_back(make_diag(asset, "warning", "image.grounding", buf + where,
                                        "Draw the sprite so its lowest pixel lands on pivot.y*height; "
                                        "floating or sunken sprites look wrong on the grid"));
            }
        }

        // --- tiles: wrapped edges must continue the edge pattern ---
        if (asset.family == "tiles" && f.width > 4 && f.height > 4) {
            // Compare the wrapped edge against its *local* neighbourhood, not the
            // tile centre: a brick wall has strong interior lines, and that must
            // not hide (or fake) a seam.
            const double local_h = std::max(
                mean_pair_diff(f.rgba, f.width, f.height, true, 0, 1, 0, f.height),
                mean_pair_diff(f.rgba, f.width, f.height, true, f.width - 2, f.width - 1,
                               0, f.height));
            const double wrap_h = mean_pair_diff(f.rgba, f.width, f.height, true,
                                                 f.width - 1, 0, 0, f.height);
            const double local_v = std::max(
                mean_pair_diff(f.rgba, f.width, f.height, false, 0, 1, 0, f.width),
                mean_pair_diff(f.rgba, f.width, f.height, false, f.height - 2, f.height - 1,
                               0, f.width));
            const double wrap_v = mean_pair_diff(f.rgba, f.width, f.height, false,
                                                 f.height - 1, 0, 0, f.width);
            const double limit_h = local_h * s.seam_factor + s.seam_tolerance;
            const double limit_v = local_v * s.seam_factor + s.seam_tolerance;
            if (wrap_h > limit_h || wrap_v > limit_v) {
                char buf[200];
                std::snprintf(buf, sizeof(buf),
                              "tile edges do not line up (horizontal %.1f vs %.1f, vertical %.1f vs %.1f)",
                              wrap_h, limit_h, wrap_v, limit_v);
                out.push_back(make_diag(asset, "warning", "image.seam", buf,
                                        "Wrap the pattern across the border: the last column must "
                                        "continue into the first column (same for rows)"));
            }
        }

        // --- pixel styles must not contain blended pixels ---
        if (!style.anti_aliased()) {
            int blended = 0;
            const std::size_t n = static_cast<std::size_t>(f.width) * static_cast<std::size_t>(f.height);
            for (std::size_t i = 0; i < n; ++i) {
                const std::uint8_t a = f.rgba[i * 4 + 3];
                if (a > 0 && a < 255) ++blended;
            }
            if (blended > 0) {
                out.push_back(make_diag(asset, "warning", "image.anti_alias",
                                        std::to_string(blended) +
                                            " partially transparent pixels although the style has "
                                            "antiAlias disabled" + where,
                                        "Set shape.antiAlias false on shapes (or author on integer "
                                        "coordinates) for pixel art; blends break the palette lock"));
            }
        }
    }
}

void check_animation_rules(const RuleAsset& asset, const std::vector<RuleFrame>& frames,
                           const RuleSettings& s, std::vector<ProjectDiagnostic>& out) {
    for (const auto& f : frames) {
        if (f.duration <= 0.0) {
            out.push_back(make_diag(asset, "error", "animation.duration",
                                    "frame " + std::to_string(f.index) + " has duration " +
                                        std::to_string(f.duration) + "ms",
                                    "Every frame needs a positive duration; zero-length frames "
                                    "are dropped by runtimes and desync the timeline"));
        }
    }
    if (frames.size() < 2) return;

    // Duplicate frames: fold into one diagnostic, a walk cycle can repeat several.
    std::vector<std::string> dups;
    for (std::size_t i = 1; i < frames.size(); ++i) {
        const auto& a = frames[i - 1];
        const auto& b = frames[i];
        if (!a.sha256.empty() && a.sha256 == b.sha256) {
            dups.push_back(std::to_string(a.index) + "=" + std::to_string(b.index));
        }
    }
    if (!dups.empty()) {
        std::string list;
        for (std::size_t i = 0; i < dups.size(); ++i) {
            if (i) list += ", ";
            list += dups[i];
        }
        out.push_back(make_diag(asset, "warning", "animation.duplicate",
                                std::to_string(dups.size()) +
                                    " consecutive frame pair(s) are pixel identical (" + list + ")",
                                "Identical consecutive frames waste runtime memory; either "
                                "vary the pose or drop one frame"));
    }

    // Loop seam: wrapping from the last frame back to the first must not be a
    // bigger jump than a step the cycle already takes. An atlas holds several
    // independent cycles side by side (a walk has one per direction), so the
    // seam is measured per run of consecutive frames sharing state+direction —
    // comparing the last frame of "left" with the first frame of "front" would
    // only ever report noise. The wrap is compared against the *median* step of
    // its own run (median, not mean/max, so a single outlier frame cannot
    // justify itself), with `loop_diff_ratio` as the absolute floor. Strips with
    // no multi-frame run fall back to the strict first-vs-last comparison.
    if (asset.loop && frames.size() > 2) {
        std::vector<std::pair<std::size_t, std::size_t>> runs; // [begin, end)
        std::size_t run_begin = 0;
        for (std::size_t i = 1; i < frames.size(); ++i) {
            if (frames[i].state != frames[i - 1].state ||
                frames[i].direction != frames[i - 1].direction) {
                runs.emplace_back(run_begin, i);
                run_begin = i;
            }
        }
        runs.emplace_back(run_begin, frames.size());

        double worst_margin = 0.0, worst_seam = 0.0, worst_median = 0.0;
        int worst_last = 0, worst_first = 0;
        bool any_run = false;
        for (const auto& [b, e] : runs) {
            if (e - b < 3) continue;
            any_run = true;
            std::vector<double> steps;
            steps.reserve(e - b - 1);
            for (std::size_t i = b + 1; i < e; ++i) {
                steps.push_back(frame_diff_ratio(frames[i - 1], frames[i]));
            }
            // Lower median: with an even step count the smaller middle value wins, so a
            // single oversized step cannot talk the rule out of a real jump.
            const auto mid = steps.begin() + static_cast<std::ptrdiff_t>((steps.size() - 1) / 2);
            std::nth_element(steps.begin(), mid, steps.end());
            const double median_step = *mid;
            const double seam = frame_diff_ratio(frames[b], frames[e - 1]);
            const double margin = seam - std::max(s.loop_diff_ratio, s.seam_factor * median_step);
            if (margin > worst_margin) {
                worst_margin = margin;
                worst_seam = seam;
                worst_median = median_step;
                worst_first = frames[b].index;
                worst_last = frames[e - 1].index;
            }
        }
        if (any_run) {
            if (worst_margin > 0.0) {
                char buf[240];
                std::snprintf(buf, sizeof(buf),
                              "loop seam differs on %.0f%% of pixels between frames %d and %d, "
                              "while the median step of that cycle differs by %.0f%%",
                              worst_seam * 100.0, worst_last, worst_first, worst_median * 100.0);
                out.push_back(make_diag(asset, "warning", "animation.loop", buf,
                                        "Close the cycle: the wrap back to the first pose must be "
                                        "no bigger than a normal step, or set loop=false for a "
                                        "one-shot effect"));
            }
        } else {
            const double ratio = frame_diff_ratio(frames.front(), frames.back());
            if (ratio > s.loop_diff_ratio) {
                char buf[160];
                std::snprintf(buf, sizeof(buf),
                              "loop seam differs on %.0f%% of pixels between the last and first "
                              "frame",
                              ratio * 100.0);
                out.push_back(make_diag(asset, "warning", "animation.loop", buf,
                                        "Close the cycle: the last pose must return to the first, "
                                        "or set loop=false for one-shot effects"));
            }
        }
    }

    // Jitter: bounds centre should not teleport between frames of one sequence.
    // Effects (vfx) are supposed to travel across the frame, so skip them.
    if (asset.family == "vfx") return;
    for (std::size_t i = 1; i < frames.size(); ++i) {
        const auto& a = frames[i - 1];
        const auto& b = frames[i];
        if (a.state != b.state || a.direction != b.direction) continue;
        if (!a.rgba || !b.rgba) continue;
        const Bounds ba = frame_bounds(a.rgba, a.width, a.height);
        const Bounds bb = frame_bounds(b.rgba, b.width, b.height);
        if (!ba.any || !bb.any) continue;
        const double dx = ((bb.min_x + bb.max_x) - (ba.min_x + ba.max_x)) / 2.0;
        const double dy = ((bb.min_y + bb.max_y) - (ba.min_y + ba.max_y)) / 2.0;
        if (std::abs(dx) > s.jitter_px || std::abs(dy) > s.jitter_px) {
            char buf[200];
            std::snprintf(buf, sizeof(buf),
                          "bounds centre jumps by (%+.1f, %+.1f)px between frames %d and %d",
                          dx, dy, a.index, b.index);
            out.push_back(make_diag(asset, "warning", "animation.jitter", buf,
                                    "Keep the pivot stable across a sequence; a jumping centre "
                                    "makes the sprite wobble when the runtime aligns to pivot"));
        }
    }
}

void check_metadata_rules(const RuleAsset& asset, const std::vector<RuleFrame>& frames,
                          std::vector<ProjectDiagnostic>& out) {
    if (asset.pivot_x < 0.0 || asset.pivot_x > 1.0 || asset.pivot_y < 0.0 || asset.pivot_y > 1.0) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "pivot (%g, %g) is outside the 0..1 unit square",
                      asset.pivot_x, asset.pivot_y);
        out.push_back(make_diag(asset, "error", "metadata.pivot", buf,
                                "Set pivot to unit coordinates: 0.5,1.0 means bottom centre"));
    }
    for (const auto& c : asset.collision) {
        const bool empty = c.w <= 0.0 || c.h <= 0.0;
        const bool outside = c.x < 0.0 || c.y < 0.0 ||
                             c.x + c.w > static_cast<double>(asset.width) + 0.01 ||
                             c.y + c.h > static_cast<double>(asset.height) + 0.01;
        if (empty || outside) {
            out.push_back(make_diag(asset, "error", "metadata.collision",
                                    "collision box '" + (c.name.empty() ? std::string("(unnamed)") : c.name) +
                                        "' is " + (empty ? "empty" : "outside the frame"),
                                    "Collision boxes must have positive size and stay inside "
                                    "the frame rect"));
        }
    }
    std::set<std::string> names;
    for (const auto& f : frames) {
        if (f.name.empty()) continue;
        if (!names.insert(f.name).second) {
            out.push_back(make_diag(asset, "error", "metadata.frame_name",
                                    "duplicate frame name '" + f.name + "'",
                                    "Frame names become atlas keys; duplicates overwrite each "
                                    "other in sprite sheets"));
        }
        if (asset.width > 0 && asset.height > 0 &&
            (f.width != asset.width || f.height != asset.height)) {
            out.push_back(make_diag(asset, "error", "metadata.frame_size",
                                    "frame '" + f.name + "' is " + std::to_string(f.width) + "x" +
                                        std::to_string(f.height) + " but the asset declares " +
                                        std::to_string(asset.width) + "x" + std::to_string(asset.height),
                                    "All frames of one asset must share the declared size; the "
                                    "atlas packer assumes a fixed rect"));
        }
    }
}

} // namespace

double frame_coverage(const std::uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return -1.0;
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::size_t covered = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (rgba[i * 4 + 3] >= 16) ++covered;
    }
    return static_cast<double>(covered) / static_cast<double>(n);
}

std::vector<ProjectDiagnostic> run_asset_rules(const RuleAsset& asset,
                                               const std::vector<RuleFrame>& frames,
                                               const StylePack& style,
                                               const RuleSettings& settings) {
    std::vector<ProjectDiagnostic> out;
    if (settings.metadata) check_metadata_rules(asset, frames, out);
    if (settings.image) check_image_rules(asset, frames, style, settings, out);
    if (settings.animation) check_animation_rules(asset, frames, settings, out);
    return out;
}

} // namespace pml