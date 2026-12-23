// ==========================================================================================================================================================================================================================================═
// PML Project Builder — template execution, deterministic rendering, style
// lint, content-addressed cache, atlas/Aseprite sheets, contact sheets and
// atomic publication of <out>/assets.json.
// ==========================================================================================================================================================================================================================================═

#include "project_internal.h"

#include "pml/api/api.h"
#include "pml/api/context.h"
#include "pml/backend/backend.h"
#include "pml/backend/registry.h"
#include "pml/core/types.h"
#include "pml/core/version.h"
#include "pml/graphics/objects.h"
#include "pml/layer/aseprite_writer.h"
#include "pml/layer/compositor.h"
#include "pml/layer/spritesheet.h"
#include "pml/project/baseline.h"
#include "pml/project/exporters.h"
#include "pml/project/rules.h"
#include "pml/sprites/style.h"
#include "pml/sprites/style_lint.h"
#include "pml/sprites/style_pack.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <vector>

namespace pml {

namespace pd = project_detail;
using pd::add_diag;
using pd::json;

namespace project_detail {
namespace {

// ==========================================================================================================================================================================================================================================═
// Small helpers
// ==========================================================================================================================================================================================================================================═

std::string pad2(int n) {
    return (n < 10 ? "0" : "") + std::to_string(n);
}

std::string json_number(const json& v) {
    if (v.is_number_integer()) return std::to_string(v.get<int64_t>());
    if (v.is_number_float()) {
        std::string s = std::format("{}", v.get<double>());
        if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
            s.find('E') == std::string::npos && s.find("inf") == std::string::npos &&
            s.find("nan") == std::string::npos) {
            s += ".0";
        }
        return s;
    }
    return "0";
}

std::string pml_string_literal(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

bool json_to_pml(const json& v, std::string& out) {
    if (v.is_null()) { out = "()"; return true; }
    if (v.is_boolean()) { out = v.get<bool>() ? "#t" : "#f"; return true; }
    if (v.is_number()) { out = json_number(v); return true; }
    if (v.is_string()) { out = pml_string_literal(v.get<std::string>()); return true; }
    if (v.is_array()) {
        std::string s = "(list";
        for (const auto& e : v) {
            std::string lit;
            if (!json_to_pml(e, lit)) return false;
            s += " " + lit;
        }
        s += ")";
        out = s;
        return true;
    }
    return false; // object params are not supported by the template entry protocol
}

std::string build_entry_call(const std::string& entry, const json& params) {
    std::string call = "(" + entry;
    if (params.is_object()) {
        for (auto it = params.begin(); it != params.end(); ++it) {
            std::string lit;
            if (!json_to_pml(it.value(), lit)) continue;
            call += " :" + it.key() + " " + lit;
        }
    }
    call += ")";
    return call;
}

std::string canonical_path_str(const fs::path& p) {
    std::error_code ec;
    fs::path n = fs::weakly_canonical(p, ec);
    if (ec) n = p.lexically_normal();
    return n.string();
}

bool path_inside(const fs::path& child, const fs::path& parent) {
    const std::string c = canonical_path_str(child);
    const std::string p = canonical_path_str(parent);
    if (c == p) return true;
    if (c.size() <= p.size()) return false;
    if (c.compare(0, p.size(), p) != 0) return false;
    const char next = c[p.size()];
    return next == '/' || next == '\\';
}

std::uint32_t parse_hex_rgba(const std::string& hex) {
    if (!is_hex_color(hex)) return 0;
    std::string h = hex.substr(1);
    if (h.size() == 3) {
        h = std::string{h[0], h[0], h[1], h[1], h[2], h[2], 'f', 'f'};
    } else if (h.size() == 6) {
        h += "ff";
    }
    try {
        const std::uint32_t v = static_cast<std::uint32_t>(std::stoul(h, nullptr, 16));
        return v;
    } catch (...) {
        return 0;
    }
}

struct Bounds {
    int x = 0, y = 0, w = 0, h = 0;
    int min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    bool any = false;
};

bool compute_bounds(const std::vector<std::uint8_t>& rgba, int w, int h, Bounds& b) {
    if (rgba.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4) return false;
    int min_x = w, min_y = h, max_x = -1, max_y = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::uint8_t a = rgba[(static_cast<std::size_t>(y) * w + x) * 4 + 3];
            if (a == 0) continue;
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
        }
    }
    if (max_x < 0) {
        b = Bounds{};
        return false;
    }
    b.any = true;
    b.min_x = min_x; b.min_y = min_y; b.max_x = max_x; b.max_y = max_y;
    b.x = min_x; b.y = min_y;
    b.w = max_x - min_x + 1;
    b.h = max_y - min_y + 1;
    return true;
}

json bounds_json(const Bounds& b) {
    return json{{"x", b.x}, {"y", b.y}, {"w", b.w}, {"h", b.h}};
}

std::string extract_pml_error_message(const json& err) {
    if (err.is_null()) return "unknown render error";
    if (err.is_object()) {
        std::string msg = err.value("message", "render error");
        if (err.contains("hint") && err["hint"].is_string() && !err["hint"].get<std::string>().empty()) {
            msg += " (" + err["hint"].get<std::string>() + ")";
        }
        return msg;
    }
    return err.dump();
}

std::string extract_pml_error_hint(const json& err) {
    if (err.is_object() && err.contains("hint") && err["hint"].is_string()) {
        return err["hint"].get<std::string>();
    }
    return {};
}

bool extract_json_error(const json& err, int& line, int& col) {
    line = col = 0;
    if (!err.is_object()) return false;
    if (err.contains("line") && err["line"].is_number_integer()) line = err["line"].get<int>();
    if (err.contains("column") && err["column"].is_number_integer()) col = err["column"].get<int>();
    return line > 0 || col > 0;
}

std::string relative_to(const fs::path& p, const fs::path& base) {
    std::error_code ec;
    fs::path rel = fs::relative(p, base, ec);
    if (ec) return p.string();
    return rel.generic_string();
}

// ==========================================================================================================================================================================================================================================═
// Output path resolution
// ==========================================================================================================================================================================================================================================═

struct FrameSpec {
    Value image;
    std::string name;
    std::string state;
    std::string direction;
    double duration = 100.0;
};

std::string substitute_pattern(const std::string& pattern, const ResolvedJob& job,
                               const std::string& state, const std::string& direction,
                               const std::string& frame_str, const std::string& name) {
    std::string out;
    for (std::size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{') {
            const std::size_t close = pattern.find('}', i);
            if (close != std::string::npos) {
                const std::string key = pattern.substr(i + 1, close - i - 1);
                if (key == "id") { out += job.id; i = close + 1; continue; }
                if (key == "variant") { out += job.variant_id; i = close + 1; continue; }
                if (key == "state") { out += state; i = close + 1; continue; }
                if (key == "direction") { out += direction; i = close + 1; continue; }
                if (key == "frame") { out += frame_str; i = close + 1; continue; }
                if (key == "name") { out += name; i = close + 1; continue; }
            }
        }
        out.push_back(pattern[i]);
        ++i;
    }
    return out;
}

std::string resolve_frame_path(const ResolvedJob& job, bool single, int frame_index,
                               int frame_count, const FrameSpec& frame) {
    const std::string frame_str = pad2(frame_index);
    auto ensure_png = [](std::string p) {
        if (p.size() >= 4 && lower_ascii(p.substr(p.size() - 4)) == ".png") return p;
        if (!p.empty() && p.back() == '/') {
            p += "image";
        }
        return p + ".png";
    };
    if (job.has_output_pattern) {
        const bool has_frame_ph = job.output_pattern.find("{frame}") != std::string::npos;
        std::string p = substitute_pattern(job.output_pattern, job, frame.state,
                                           frame.direction, frame_str, frame.name);
        if (p.empty()) p = job.display_id;
        if (!single && frame_count > 1 && !has_frame_ph) {
            // Insert frame suffix before the extension.
            const std::size_t dot = p.find_last_of('.');
            const std::size_t slash = p.find_last_of('/');
            if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
                p = p.substr(0, dot) + "__f" + frame_str + p.substr(dot);
            } else {
                p += "__f" + frame_str;
            }
        }
        return ensure_png(p);
    }
    if (single) return job.display_id + ".png";
    std::string p = job.display_id;
    if (!frame.state.empty()) p += "__" + frame.state;
    if (!frame.direction.empty()) p += "__" + frame.direction;
    p += "__f" + frame_str + ".png";
    return p;
}

// ==========================================================================================================================================================================================================================================═
// Job execution data
// ==========================================================================================================================================================================================================================================═

struct BuiltFrame {
    std::string path;      ///< relative to out root
    int width = 0;
    int height = 0;
    std::string name;
    std::string state;
    std::string direction;
    double duration = 100.0;
};

struct JobOutcome {
    const ResolvedJob* job = nullptr;
    std::string status;     ///< built | cached | failed
    bool ok = false;
    json entry = json::object();
    std::vector<BuiltFrame> frames;
    std::string template_used;
    bool loop = true;
};

struct JobResultInternal {
    bool ok = false;
    JobOutcome outcome;
    std::vector<ProjectDiagnostic> diags;
    std::string cache_key;
    std::string style_hash;
    std::string source_hash;
};

struct RenderEnv {
    RenderBackend& backend;
    const LoadedProject& project;
    fs::path staging;
    std::set<std::string>& claimed_paths;
    std::map<std::string, std::string>& claimed_by;
    bool rules = true;
    std::mutex* claim_mutex = nullptr; ///< Guards claimed_paths/claimed_by in worker mode
};

enum class ClaimStatus { claimed, unsafe, collision };

/// Reserve an output path for one asset. In parallel builds several workers can
/// reach the same path; the mutex keeps the "who owns it" answer stable.
ClaimStatus claim_output(RenderEnv& env, const std::string& rel, const std::string& display,
                         std::string& owner) {
    if (!is_safe_output_path(rel)) return ClaimStatus::unsafe;
    std::unique_lock<std::mutex> lock;
    if (env.claim_mutex) lock = std::unique_lock<std::mutex>(*env.claim_mutex);
    auto it = env.claimed_by.find(rel);
    if (it != env.claimed_by.end()) {
        const std::string& a = it->second;
        const std::string& b = display;
        owner = (a < b) ? (a + "' and '" + b) : (b + "' and '" + a);
        return ClaimStatus::collision;
    }
    env.claimed_paths.insert(rel);
    env.claimed_by[rel] = display;
    return ClaimStatus::claimed;
}

// ==========================================================================================================================================================================================================================================═
// Parse template return value into frames + bundle fields
// ==========================================================================================================================================================================================================================================═

bool parse_frame_descriptor(const Value& v, double default_duration, FrameSpec& out,
                            std::string& err) {
    if (v.is_graphic_object() || v.is_composition()) {
        out.image = v;
        out.duration = default_duration;
        return true;
    }
    if (v.is_hash()) {
        auto h = *v.as_hash();
        auto img_it = h->data.find("image");
        if (img_it == h->data.end() ||
            (!img_it->second.is_graphic_object() && !img_it->second.is_composition())) {
            err = "frame descriptor requires an 'image' GraphicObject/Composition";
            return false;
        }
        out.image = img_it->second;
        auto get_str = [&](const char* k) -> std::string {
            auto it = h->data.find(k);
            if (it != h->data.end() && it->second.is_string()) return *it->second.as_string();
            return {};
        };
        out.name = get_str("name");
        out.state = get_str("state");
        out.direction = get_str("direction");
        out.duration = default_duration;
        auto dur = h->data.find("duration");
        if (dur != h->data.end() && dur->second.is_number()) {
            out.duration = dur->second.to_double();
        }
        return true;
    }
    err = "expected a GraphicObject, Composition, or bundle hash with 'frames'";
    return false;
}

struct BundleInfo {
    std::vector<FrameSpec> frames;
    std::uint32_t background = 0x00000000;
    bool has_background = false;
    bool has_pivot = false;
    double pivot_x = 0.5, pivot_y = 0.5;
    bool has_tags = false;
    std::vector<std::string> tags;
    bool has_collision = false;
    std::vector<CollisionBox> collision;
    bool has_loop = false;
    bool loop = true;
    double fps = 0.0;
};

bool parse_bundle(const Value& v, double default_duration, BundleInfo& out, std::string& err) {
    if (!v.is_hash()) {
        FrameSpec f;
        if (!parse_frame_descriptor(v, default_duration, f, err)) return false;
        out.frames.push_back(std::move(f));
        return true;
    }
    auto h = *v.as_hash();
    auto fr_it = h->data.find("frames");
    if (fr_it == h->data.end() || !fr_it->second.is_list()) {
        err = "bundle hash must contain a 'frames' list";
        return false;
    }
    auto list = *fr_it->second.as_list();
    if (!list || list->elements.empty()) {
        err = "bundle 'frames' list is empty";
        return false;
    }
    for (const auto& e : list->elements) {
        FrameSpec f;
        if (!parse_frame_descriptor(e, default_duration, f, err)) return false;
        out.frames.push_back(std::move(f));
    }
    auto bg = h->data.find("background");
    if (bg != h->data.end() && bg->second.is_string()) {
        const std::string s = *bg->second.as_string();
        if (is_hex_color(s)) {
            out.background = parse_hex_rgba(s);
            out.has_background = true;
        }
    }
    auto piv = h->data.find("pivot");
    if (piv != h->data.end() && piv->second.is_list()) {
        auto pl = *piv->second.as_list();
        if (pl && pl->elements.size() == 2 && pl->elements[0].is_number() &&
            pl->elements[1].is_number()) {
            const double x = pl->elements[0].to_double();
            const double y = pl->elements[1].to_double();
            if (x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0) {
                out.pivot_x = x; out.pivot_y = y; out.has_pivot = true;
            }
        }
    }
    auto tags_it = h->data.find("tags");
    if (tags_it != h->data.end() && tags_it->second.is_list()) {
        auto tl = *tags_it->second.as_list();
        if (tl) {
            for (const auto& t : tl->elements) {
                if (t.is_string()) out.tags.push_back(*t.as_string());
            }
            out.has_tags = true;
        }
    }
    auto col_it = h->data.find("collision");
    if (col_it != h->data.end() && col_it->second.is_list()) {
        auto cl = *col_it->second.as_list();
        if (cl) {
            for (const auto& cb : cl->elements) {
                if (!cb.is_hash()) continue;
                auto ch = *cb.as_hash();
                auto num = [&](const char* k) -> double {
                    auto it = ch->data.find(k);
                    return (it != ch->data.end() && it->second.is_number()) ? it->second.to_double() : 0.0;
                };
                CollisionBox box;
                box.x = num("x"); box.y = num("y"); box.w = num("w"); box.h = num("h");
                auto nm = ch->data.find("name");
                if (nm != ch->data.end() && nm->second.is_string()) box.name = *nm->second.as_string();
                if (box.w > 0 && box.h > 0) out.collision.push_back(std::move(box));
            }
            out.has_collision = true;
        }
    }
    auto loop_it = h->data.find("loop");
    if (loop_it != h->data.end() && loop_it->second.is_bool()) {
        out.loop = loop_it->second.bool_val();
        out.has_loop = true;
    }
    auto fps_it = h->data.find("fps");
    if (fps_it != h->data.end() && fps_it->second.is_number() && fps_it->second.to_double() > 0) {
        out.fps = fps_it->second.to_double();
    }
    return true;
}

// ==========================================================================================================================================================================================================================================═
// Template / source execution
// ==========================================================================================================================================================================================================================================═

bool load_project_styles(PMLRuntime& rt, const LoadedProject& p, std::string& err) {
    for (const auto& abs : p.style_abs_paths) {
        auto res = rt.context().styles->load_style_pack_file(abs);
        if (!res) {
            err = res.error().message;
            return false;
        }
    }
    return true;
}

bool write_staged_png(RenderBackend& backend, Surface& surface, const fs::path& staging,
                      const std::string& rel, std::uint32_t* bg_out, std::string& err) {
    if (!is_safe_output_path(rel)) {
        err = "unsafe output path: " + rel;
        return false;
    }
    const fs::path abs = (staging / rel).lexically_normal();
    if (!path_inside(abs, staging)) {
        err = "output path escapes the output directory: " + rel;
        return false;
    }
    std::error_code ec;
    fs::create_directories(abs.parent_path(), ec);
    auto s = backend.save_image(surface, abs.string(), "png");
    if (!s) {
        err = s.error().message;
        return false;
    }
    if (bg_out) *bg_out = 0;
    return true;
}

void add_style_lint_diags(const StylePack&, const std::vector<StyleLintIssue>& issues,
                          const ResolvedJob& job, const std::string& file,
                          std::vector<ProjectDiagnostic>& diags, bool& ok) {
    // Anti-alias blends are numerous and all carry the same meaning: fold them
    // into one diagnostic so the report stays readable for agents.
    int aa_pixels = 0;
    int aa_colors = 0;
    for (const auto& issue : issues) {
        if (issue.severity == "warning" && issue.code == "style.check.palette") {
            ++aa_colors;
            aa_pixels += issue.count;
            continue;
        }
        add_diag(diags, issue.severity, issue.code,
                 "asset '" + job.display_id + "': " + issue.message,
                 issue.hint, job.id, file, issue.line, issue.column, issue.rule);
        if (issue.severity == "error") ok = false;
    }
    if (aa_colors > 0) {
        add_diag(diags, "warning", "style.check.palette",
                 "asset '" + job.display_id + "': " + std::to_string(aa_pixels) +
                     " anti-alias blend pixels (" + std::to_string(aa_colors) +
                     " distinct colors) fall outside the palette",
                 "Expected while shape.antiAlias is on; set shape.antiAlias to false for hard-edged pixel art",
                 job.id, file, 0, 0, "paletteOnly");
    }
}

JobResultInternal run_template_job(RenderEnv& env, const ResolvedJob& job,
                                   const StylePack& eff_for_cache) {
    JobResultInternal out;
    out.outcome.job = &job;
    const fs::path staging_abs = env.staging;
    RenderBackend& backend = env.backend;
    auto& diags = out.diags;
    bool job_ok = true;
    const std::string file = job.tmpl->metadata_path;
    const fs::path impl_abs(job.tmpl->implementation_path);

    BundleInfo bundle;
    bool parsed_value = false;

    // The runtime stays alive until the frames are written: composite frames
    // resolve palette/style state through PMLContext at draw time, so a scope
    // limited to evaluation would silently fall back to another thread's state.
    PMLRuntime rt;
    PMLContextScope scope(rt.context());
    {
        std::string style_err;
        if (!load_project_styles(rt, env.project, style_err)) {
            add_diag(diags, "error", normalize_code(style_err, "style.schema.invalid"),
                     style_err, "", job.id, file);
            job_ok = false;
        } else {
            auto bind = begin_asset_binding(job.id, job.variant_id, job.seed, job.style_name,
                                            job.style_overrides, job.width, job.height);
            if (!bind) {
                add_diag(diags, "error", normalize_code(bind.error().message, "style.schema.invalid"),
                         bind.error().message, bind.error().repair_hint.value_or(""), job.id, file);
                job_ok = false;
            } else {
                std::string src;
                if (!read_text_file(impl_abs, src)) {
                    add_diag(diags, "error", "project.template.missing",
                             "cannot read template implementation: " + impl_abs.string(), "", job.id, file);
                    job_ok = false;
                } else {
                    // Guard against templates that mutate the process / render themselves.
                    if (src.find("(render ") != std::string::npos ||
                        src.find("(render\"") != std::string::npos) {
                        add_diag(diags, "error", "template.render-unexpected",
                                 "template implementation must be a pure procedure; found (render ...) call",
                                 "Return a GraphicObject, Composition or bundle hash instead", job.id, file);
                        job_ok = false;
                    }
                }
                if (job_ok) {
                    auto defs = rt.execute(src, impl_abs.string());
                    if (!defs.success) {
                        const json& err = defs.error.value_or(json::object());
                        int line = 0, col = 0;
                        extract_json_error(err, line, col);
                        add_diag(diags, "error", "render.error",
                                 "template '" + job.tmpl->name + "' failed to load: " +
                                 extract_pml_error_message(err), extract_pml_error_hint(err),
                                 job.id, impl_abs.string(), line, col);
                        job_ok = false;
                    } else {
                        const std::string call = build_entry_call(job.tmpl->entry, job.params);
                        auto ev = rt.evaluate_raw(call, impl_abs.string());
                        if (!ev.success) {
                            int line = 0, col = 0;
                            extract_json_error(ev.error, line, col);
                            add_diag(diags, "error", "render.error",
                                     "template '" + job.tmpl->name + "' entry '" + job.tmpl->entry +
                                     "' failed: " + extract_pml_error_message(ev.error),
                                     extract_pml_error_hint(ev.error), job.id, impl_abs.string(), line, col);
                            job_ok = false;
                        } else {
                            double fps = 12.0;
                            if (job.params.is_object() && job.params.contains("fps") &&
                                job.params["fps"].is_number() && job.params["fps"].get<double>() > 0) {
                                fps = job.params["fps"].get<double>();
                            } else if (job.tmpl->defaults.contains("fps")) {
                                fps = job.tmpl->defaults["fps"].get<double>();
                            }
                            std::string perr;
                            if (!parse_bundle(ev.value, fps > 0 ? 1000.0 / fps : 100.0, bundle, perr)) {
                                add_diag(diags, "error", "render.template.invalid",
                                         "template '" + job.tmpl->name + "' returned an invalid frame value: " + perr,
                                         "Return a GraphicObject, Composition, or { frames: [...] } bundle",
                                         job.id, impl_abs.string());
                                job_ok = false;
                            } else {
                                parsed_value = true;
                            }
                        }
                    }
                }
                end_asset_binding();
            }
        }
    }
    if (!parsed_value) {
        out.ok = false;
        out.outcome.status = "failed";
        json failed = json::object();
        failed["id"] = job.id;
        if (!job.variant_id.empty()) failed["variant"] = job.variant_id;
        failed["family"] = job.family;
        if (job.tmpl) failed["template"] = job.tmpl->name;
        failed["style"] = job.style_name;
        failed["seed"] = job.seed;
        failed["status"] = "failed";
        failed["tags"] = job.explicit_tags;
        failed["pivot"] = json::array({job.pivot_x, job.pivot_y});
        failed["collision"] = json::array();
        failed["frames"] = json::array();
        failed["outputs"] = json::array();
        out.outcome.entry = std::move(failed);
        return out;
    }

    // ---- Bundle + manifest metadata ----
    std::vector<std::string> tags;
    {
        std::set<std::string> seen;
        auto add_tag = [&](const std::string& t) {
            if (!t.empty() && seen.insert(t).second) tags.push_back(t);
        };
        if (job.tmpl) for (const auto& t : job.tmpl->tags) add_tag(t);
        if (job.tags_explicit) for (const auto& t : job.explicit_tags) add_tag(t);
        if (bundle.has_tags) for (const auto& t : bundle.tags) add_tag(t);
    }
    double pivot_x = job.pivot_x, pivot_y = job.pivot_y;
    if (!job.pivot_explicit && bundle.has_pivot) {
        pivot_x = bundle.pivot_x; pivot_y = bundle.pivot_y;
    }
    std::vector<CollisionBox> collision;
    if (job.collision_explicit) collision = job.explicit_collision;
    else if (bundle.has_collision) collision = bundle.collision;

    bool loop = true;
    if (job.params.is_object() && job.params.contains("loop") && job.params["loop"].is_boolean()) {
        loop = job.params["loop"].get<bool>();
    } else if (bundle.has_loop) {
        loop = bundle.loop;
    }
    out.outcome.loop = loop;

    // ---- Render frames ----
    const std::string kind = (job.tmpl && job.tmpl->outputs.contains("kind"))
        ? job.tmpl->outputs["kind"].get<std::string>() : "single";
    const bool single = (kind == "single");
    if (single && bundle.frames.size() != 1) {
        add_diag(diags, "error", "render.template.invalid",
                 "template '" + job.tmpl->name + "' has outputs.kind 'single' but returned " +
                 std::to_string(bundle.frames.size()) + " frames", "", job.id, file);
        job_ok = false;
    }
    const int frame_count = static_cast<int>(bundle.frames.size());
    const std::uint32_t bg = bundle.has_background ? bundle.background : 0x00000000;
    Bounds total_bounds;
    json frames_json = json::array();
    json outputs_json = json::array();

    // Pixels are kept for the rule engine: a few MB at most per job and it
    // avoids re-reading the PNGs from disk afterwards.
    std::vector<std::vector<std::uint8_t>> rule_pixels;
    std::vector<RuleFrame> rule_frames;
    rule_pixels.reserve(static_cast<std::size_t>(frame_count));
    rule_frames.reserve(static_cast<std::size_t>(frame_count));

    // Pixel-art style packs render with hard edges; everything else keeps
    // anti-aliasing so curved silhouettes stay smooth.
    backend.set_anti_alias(eff_for_cache.anti_aliased());

    for (int fi = 0; fi < frame_count; ++fi) {
        const FrameSpec& fs_spec = bundle.frames[fi];
        const std::string rel = resolve_frame_path(job, single, fi, frame_count, fs_spec);
        std::string owner;
        const ClaimStatus claim = claim_output(env, rel, job.display_id, owner);
        if (claim == ClaimStatus::unsafe) {
            add_diag(diags, "error", "project.path.invalid",
                     "resolved output path is invalid for asset '" + job.display_id + "': " + rel,
                     "Check the asset/variant 'output' pattern", job.id, file);
            job_ok = false;
            continue;
        }
        if (claim == ClaimStatus::collision) {
            add_diag(diags, "error", "project.output.collision",
                     "output path '" + rel + "' is produced by both '" + owner + "'",
                     "Use distinct output patterns or remove the duplicate asset", job.id, file);
            job_ok = false;
            continue;
        }

        std::unique_ptr<Surface> surface;
        if (fs_spec.image.is_graphic_object()) {
            auto go = *fs_spec.image.as_graphic_object();
            auto s = backend.draw_to_new_surface(*go, job.width, job.height, bg);
            if (!s) {
                add_diag(diags, "error", "render.error",
                         "failed to draw frame " + std::to_string(fi) + " for '" + job.display_id +
                         "': " + s.error().message, "", job.id, file);
                job_ok = false;
                continue;
            }
            surface = std::move(*s);
        } else if (fs_spec.image.is_composition()) {
            auto comp = *fs_spec.image.as_composition();
            if (!comp) {
                add_diag(diags, "error", "render.template.invalid",
                         "frame image composition is null for '" + job.display_id + "'", "", job.id, file);
                job_ok = false;
                continue;
            }
            if (comp->canvas_size().width != job.width || comp->canvas_size().height != job.height) {
                add_diag(diags, "error", "render.size.mismatch",
                         "composition canvas " + std::to_string(comp->canvas_size().width) + "x" +
                         std::to_string(comp->canvas_size().height) + " does not match resolved size " +
                         std::to_string(job.width) + "x" + std::to_string(job.height) +
                         " for asset '" + job.display_id + "'",
                         "Use the resolved size or return a GraphicObject", job.id, file);
                job_ok = false;
                continue;
            }
            Compositor compositor(backend);
            auto s = compositor.render(*comp);
            if (!s) {
                add_diag(diags, "error", "render.error",
                         "failed to render composition for '" + job.display_id + "': " +
                         s.error().message, "", job.id, file);
                job_ok = false;
                continue;
            }
            surface = std::move(*s);
        } else {
            add_diag(diags, "error", "render.template.invalid",
                     "unsupported frame image value for '" + job.display_id + "'", "", job.id, file);
            job_ok = false;
            continue;
        }

        const fs::path abs = (staging_abs / rel).lexically_normal();
        std::error_code ec;
        fs::create_directories(abs.parent_path(), ec);
        auto sr = backend.save_image(*surface, abs.string(), "png");
        if (!sr) {
            add_diag(diags, "error", "project.io.write",
                     "failed to write output '" + rel + "' for '" + job.display_id + "': " + sr.error().message,
                     "", job.id, file);
            job_ok = false;
            continue;
        }

        int rw = 0, rh = 0;
        std::vector<std::uint8_t> rgba;
        auto pr = backend.read_pixels(*surface, rw, rh, rgba);
        Bounds fb;
        if (pr) compute_bounds(rgba, rw, rh, fb);

        // Style lint: paletteOnly / maxColors on rendered pixels.
        if (pr) {
            auto issues = lint_image_pixels(eff_for_cache, rgba.data(), rw, rh);
            add_style_lint_diags(eff_for_cache, issues, job, file, diags, job_ok);
        }
        // Margin constraint (tiles are seamless and exempt).
        if (job.family != "tiles" && eff_for_cache.constraints.margin &&
            *eff_for_cache.constraints.margin > 0) {
            const int m = *eff_for_cache.constraints.margin;
            // An asset pinned to its bottom edge (pivot.y == 1, i.e. props and
            // characters standing on the ground line) cannot also keep a bottom
            // margin: the baseline *is* the canvas bottom. Left, right and top
            // stay enforced.
            const bool grounded = job.pivot_y >= 0.999;
            if (fb.any) {
                if (fb.x < m || fb.y < m || fb.x + fb.w > job.width - m ||
                    (!grounded && fb.y + fb.h > job.height - m)) {
                    add_diag(diags, "error", "asset.margin.violation",
                             "asset '" + job.display_id + "' bounds (" + std::to_string(fb.x) + "," +
                             std::to_string(fb.y) + " " + std::to_string(fb.w) + "x" +
                             std::to_string(fb.h) + ") violate style margin " + std::to_string(m),
                             "Keep visible content inside the style margin or adjust constraints.margin",
                             job.id, file, 0, 0, "margin");
                    job_ok = false;
                }
            } else {
                add_diag(diags, "warning", "asset.alpha.empty",
                         "asset '" + job.display_id + "' frame " + std::to_string(fi) + " is fully transparent",
                         "", job.id, file, 0, 0, "alpha");
            }
        }
        // Frame size sanity (backend should always match resolved size).
        if (rw != job.width || rh != job.height) {
            add_diag(diags, "warning", "render.size.mismatch",
                     "frame " + std::to_string(fi) + " of '" + job.display_id + "' rendered at " +
                     std::to_string(rw) + "x" + std::to_string(rh) + " instead of " +
                     std::to_string(job.width) + "x" + std::to_string(job.height),
                     "", job.id, file);
        }
        // Union bounds
        if (fb.any) {
            if (!total_bounds.any) {
                total_bounds = fb;
            } else {
                total_bounds.min_x = std::min(total_bounds.min_x, fb.min_x);
                total_bounds.min_y = std::min(total_bounds.min_y, fb.min_y);
                total_bounds.max_x = std::max(total_bounds.max_x, fb.max_x);
                total_bounds.max_y = std::max(total_bounds.max_y, fb.max_y);
                total_bounds.x = total_bounds.min_x;
                total_bounds.y = total_bounds.min_y;
                total_bounds.w = total_bounds.max_x - total_bounds.min_x + 1;
                total_bounds.h = total_bounds.max_y - total_bounds.min_y + 1;
            }
        }

        const std::string sha = sha256_file(abs);
        BuiltFrame bf;
        bf.path = rel;
        bf.width = rw > 0 ? rw : job.width;
        bf.height = rh > 0 ? rh : job.height;
        bf.name = fs_spec.name.empty() ? (rel.size() > 4 ? rel.substr(0, rel.size() - 4) : rel) : fs_spec.name;
        bf.state = fs_spec.state;
        bf.direction = fs_spec.direction;
        bf.duration = fs_spec.duration;
        out.outcome.frames.push_back(bf);

        RuleFrame rf;
        rf.index = fi;
        rf.width = bf.width;
        rf.height = bf.height;
        rf.path = rel;
        rf.name = bf.name;
        rf.state = bf.state;
        rf.direction = bf.direction;
        rf.duration = bf.duration;
        rf.sha256 = sha;
        if (pr) {
            rule_pixels.push_back(std::move(rgba));
            rf.rgba = rule_pixels.back().data();
        }
        rule_frames.push_back(std::move(rf));

        json fj = json::object();
        fj["index"] = fi;
        fj["name"] = bf.name;
        if (!bf.state.empty()) fj["state"] = bf.state;
        if (!bf.direction.empty()) fj["direction"] = bf.direction;
        fj["duration"] = bf.duration;
        fj["rect"] = json{{"x", 0}, {"y", 0}, {"w", bf.width}, {"h", bf.height}};
        fj["path"] = rel;
        frames_json.push_back(fj);

        json oj = json::object();
        oj["path"] = rel;
        oj["role"] = "image";
        oj["width"] = bf.width;
        oj["height"] = bf.height;
        oj["frames"] = 1;
        oj["hash"] = "sha256:" + sha;
        outputs_json.push_back(oj);
    }
    backend.set_anti_alias(true);

    // ---- Quality rules (M4) ----
    if (job_ok && !rule_frames.empty()) {
        RuleAsset ra;
        ra.asset_id = job.id;
        ra.display_id = job.display_id;
        ra.family = job.family;
        ra.template_name = job.tmpl ? job.tmpl->name : std::string();
        ra.style_name = job.style_name;
        ra.file = file;
        ra.width = job.width;
        ra.height = job.height;
        ra.pivot_x = pivot_x;
        ra.pivot_y = pivot_y;
        ra.loop = loop;
        for (const auto& c : collision) {
            ra.collision.push_back(RuleCollisionBox{c.name.value_or(std::string()), c.x, c.y, c.w, c.h});
        }
        RuleSettings rs;
        rs.image = env.rules;
        rs.animation = env.rules;
        rs.metadata = env.rules;
        for (auto& d : run_asset_rules(ra, rule_frames, eff_for_cache, rs)) {
            if (d.severity == "error") job_ok = false;
            diags.push_back(std::move(d));
        }
    }

    // ---- Report entry ----
    json entry = json::object();
    entry["id"] = job.id;
    if (!job.variant_id.empty()) entry["variant"] = job.variant_id;
    entry["family"] = job.family;
    entry["template"] = job.tmpl->name;
    entry["style"] = job.style_name;
    entry["seed"] = job.seed;
    entry["status"] = job_ok ? "built" : "failed";
    entry["tags"] = tags;
    entry["pivot"] = json::array({pivot_x, pivot_y});
    entry["bounds"] = bounds_json(total_bounds);
    json col = json::array();
    for (const auto& c : collision) col.push_back(c.to_json());
    entry["collision"] = col;
    entry["frames"] = frames_json;
    entry["outputs"] = outputs_json;
    entry["loop"] = loop;
    entry["cacheKey"] = out.cache_key;
    entry["styleHash"] = out.style_hash;
    out.outcome.entry = std::move(entry);
    out.outcome.status = job_ok ? "built" : "failed";
    out.outcome.template_used = job.tmpl->name;
    out.ok = job_ok;
    return out;
}

JobResultInternal run_source_job(RenderEnv& env, const ResolvedJob& job, const StylePack& eff) {
    JobResultInternal out;
    out.outcome.job = &job;
    auto& diags = out.diags;
    bool job_ok = true;
    const std::string file = job.source_rel;
    json outputs_json = json::array();
    json frames_json = json::array();
    Bounds total_bounds;

    std::vector<std::string> produced;
    // The runtime stays alive until the frames are written: composite frames
    // resolve palette/style state through PMLContext at draw time, so a scope
    // limited to evaluation would silently fall back to another thread's state.
    PMLRuntime rt;
    PMLContextScope scope(rt.context());
    {
        std::string style_err;
        if (!load_project_styles(rt, env.project, style_err)) {
            add_diag(diags, "error", normalize_code(style_err, "style.schema.invalid"), style_err, "", job.id, file);
            job_ok = false;
        } else {
            auto bind = begin_asset_binding(job.id, job.variant_id, job.seed, job.style_name,
                                            job.style_overrides, job.width, job.height);
            if (!bind) {
                add_diag(diags, "error", normalize_code(bind.error().message, "style.schema.invalid"),
                         bind.error().message, bind.error().repair_hint.value_or(""), job.id, file);
                job_ok = false;
            } else {
                rt.context().output_dir = env.staging.string();
                auto res = rt.execute_file(job.source_abs);
                if (!res.success) {
                    const json& err = res.error.value_or(json::object());
                    int line = 0, col = 0;
                    extract_json_error(err, line, col);
                    add_diag(diags, "error", "render.error",
                             "source asset '" + job.display_id + "' failed: " + extract_pml_error_message(err),
                             extract_pml_error_hint(err), job.id, job.source_rel, line, col);
                    job_ok = false;
                }
                produced = rt.context().output_paths();
                end_asset_binding();
            }
        }
    }

    // Style lint over the source text (hardcoded color warnings).
    if (job_ok) {
        std::string src_text;
        if (read_text_file(job.source_abs, src_text)) {
            auto issues = lint_source_colors(src_text, eff, job.source_rel);
            add_style_lint_diags(eff, issues, job, job.source_rel, diags, job_ok);
        }
    }

    std::set<std::string> seen;
    for (const auto& abs_s : produced) {
        fs::path abs(abs_s);
        if (!path_inside(abs, env.staging)) {
            add_diag(diags, "error", "project.path.invalid",
                     "source asset '" + job.display_id + "' wrote outside the output directory: " + abs_s,
                     "Use relative output paths; they are redirected under the project output directory",
                     job.id, file);
            job_ok = false;
            continue;
        }
        std::error_code ec;
        const std::string rel = fs::relative(abs, env.staging, ec).generic_string();
        if (rel.empty() || !seen.insert(rel).second) continue;
        std::string owner;
        const ClaimStatus claim = claim_output(env, rel, job.display_id, owner);
        if (claim == ClaimStatus::collision) {
            add_diag(diags, "error", "project.output.collision",
                     "output path '" + rel + "' is produced by both '" + owner + "'",
                     "", job.id, file);
            job_ok = false;
            continue;
        }
        if (claim != ClaimStatus::claimed) {
            add_diag(diags, "error", "project.path.invalid",
                     "output path '" + rel + "' is invalid for asset '" + job.display_id + "'",
                     "Use a relative output path inside the output directory", job.id, file);
            job_ok = false;
            continue;
        }

        const std::string sha = sha256_file(abs);
        json oj = json::object();
        oj["path"] = rel;
        oj["role"] = "image";
        oj["hash"] = "sha256:" + sha;
        // Probe dimensions / pixels for image outputs.
        const std::string low = lower_ascii(abs.extension().string());
        if (low == ".png" || low == ".jpg" || low == ".jpeg" || low == ".gif") {
            auto img = env.backend.load_image(abs.string());
            if (img) {
                const int w = (*img)->width, h = (*img)->height;
                oj["width"] = w;
                oj["height"] = h;
                int rw = 0, rh = 0;
                std::vector<std::uint8_t> rgba;
                if (env.backend.read_pixels(**img, rw, rh, rgba)) {
                    Bounds fb;
                    compute_bounds(rgba, rw, rh, fb);
                    if (fb.any) {
                        if (!total_bounds.any) total_bounds = fb;
                        else {
                            total_bounds.min_x = std::min(total_bounds.min_x, fb.min_x);
                            total_bounds.min_y = std::min(total_bounds.min_y, fb.min_y);
                            total_bounds.max_x = std::max(total_bounds.max_x, fb.max_x);
                            total_bounds.max_y = std::max(total_bounds.max_y, fb.max_y);
                            total_bounds.x = total_bounds.min_x; total_bounds.y = total_bounds.min_y;
                            total_bounds.w = total_bounds.max_x - total_bounds.min_x + 1;
                            total_bounds.h = total_bounds.max_y - total_bounds.min_y + 1;
                        }
                    }
                    auto issues = lint_image_pixels(eff, rgba.data(), rw, rh);
                    add_style_lint_diags(eff, issues, job, file, diags, job_ok);
                }
                const size_t fi = frames_json.size();
                json fj = json::object();
                fj["index"] = fi;
                fj["name"] = rel.size() > 4 ? rel.substr(0, rel.size() - 4) : rel;
                fj["duration"] = 100.0;
                fj["rect"] = json{{"x", 0}, {"y", 0}, {"w", w}, {"h", h}};
                fj["path"] = rel;
                frames_json.push_back(fj);
                BuiltFrame bf;
                bf.path = rel; bf.width = w; bf.height = h;
                bf.name = fj["name"].get<std::string>();
                out.outcome.frames.push_back(bf);
                // Image dimension validation when the manifest declares a size.
                if (job.has_size && (w != job.width || h != job.height)) {
                    add_diag(diags, "warning", "asset.size.mismatch",
                             "source asset '" + job.display_id + "' output '" + rel + "' is " +
                             std::to_string(w) + "x" + std::to_string(h) + " but manifest size is " +
                             std::to_string(job.width) + "x" + std::to_string(job.height),
                             "", job.id, file, 0, 0, "size");
                }
            }
        } else {
            oj["role"] = "other";
        }
        outputs_json.push_back(oj);
    }
    if (outputs_json.empty()) {
        add_diag(diags, "warning", "asset.output.empty",
                 "source asset '" + job.display_id + "' produced no output files",
                 "Call (render \"name.png\") in the source document", job.id, file);
    }

    std::vector<std::string> tags;
    if (job.tags_explicit) tags = job.explicit_tags;
    out.source_hash = "sha256:" + sha256_file(job.source_abs);
    json entry = json::object();
    entry["id"] = job.id;
    if (!job.variant_id.empty()) entry["variant"] = job.variant_id;
    entry["family"] = job.family;
    entry["source"] = job.source_rel;
    entry["style"] = job.style_name;
    entry["seed"] = job.seed;
    entry["status"] = job_ok ? "built" : "failed";
    entry["tags"] = tags;
    entry["pivot"] = json::array({job.pivot_x, job.pivot_y});
    entry["bounds"] = bounds_json(total_bounds);
    json col = json::array();
    for (const auto& c : job.explicit_collision) col.push_back(c.to_json());
    entry["collision"] = col;
    entry["frames"] = frames_json;
    entry["outputs"] = outputs_json;
    entry["loop"] = true;
    entry["cacheKey"] = out.cache_key;
    entry["styleHash"] = out.style_hash;
    entry["sourceHash"] = out.source_hash;
    out.outcome.entry = std::move(entry);
    out.outcome.status = job_ok ? "built" : "failed";
    out.ok = job_ok;
    return out;
}

// ==========================================================================================================================================================================================================================================═
// Cache key
// ==========================================================================================================================================================================================================================================═

std::string compute_cache_key(const LoadedProject& p, const ResolvedJob& job,
                              const StylePack& eff, const std::string& backend_name,
                              std::string& style_hash_out) {
    json key = json::object();
    key["schema"] = "pml.cache/1";
    key["pmlVersion"] = kVersion;
    key["backend"] = backend_name;
    const std::string style_hash = sha256_hex(canonical_json(eff.tokens));
    style_hash_out = "sha256:" + style_hash;
    key["style"] = json{{"name", eff.name}, {"hash", style_hash_out}, {"tokens", eff.tokens}};
    if (job.tmpl) {
        key["template"] = json{{"name", job.tmpl->name},
                               {"version", job.tmpl->version},
                               {"implementationHash", "sha256:" + sha256_file(job.tmpl->implementation_path)}};
        key["params"] = job.params;
    } else {
        key["source"] = json{{"path", job.source_rel},
                             {"sourceHash", "sha256:" + sha256_file(job.source_abs)}};
        key["params"] = job.params;
    }
    key["size"] = json::array({job.width, job.height});
    key["seed"] = job.seed;
    key["variant"] = job.variant_id;
    key["exports"] = p.exports;
    if (job.has_output_pattern) key["output"] = job.output_pattern;
    return sha256_hex(canonical_json(key));
}

// ==========================================================================================================================================================================================================================================═
// Sheet building
// ==========================================================================================================================================================================================================================================═

struct SheetFrame {
    const JobOutcome* outcome = nullptr;
    const BuiltFrame* frame = nullptr;
    double pivot_x = 0.5;
    double pivot_y = 0.5;
    std::string display_id;
    std::string family;
    std::string style;
    bool loop = true;
    json collision = json::array();
    std::vector<std::string> tags;
};

std::string animation_group_name(const SheetFrame& sf) {
    std::string n = sf.display_id;
    if (!sf.frame->state.empty()) n += "/" + sf.frame->state;
    if (!sf.frame->direction.empty()) n += "/" + sf.frame->direction;
    return n;
}

bool build_sheets(RenderEnv& env, const LoadedProject& p, std::vector<JobOutcome>& outcomes,
                  json& sheets_report, bool filtered, std::vector<ProjectDiagnostic>& diags,
                  bool& build_ok) {
    RenderBackend& backend = env.backend;
    const bool do_atlas = std::find(p.exports.begin(), p.exports.end(), "atlas") != p.exports.end();
    const bool do_aseprite = std::find(p.exports.begin(), p.exports.end(), "aseprite") != p.exports.end();
    const bool do_godot = std::find(p.exports.begin(), p.exports.end(), "godot") != p.exports.end();
    const bool do_texturepacker =
        std::find(p.exports.begin(), p.exports.end(), "texturepacker") != p.exports.end();
    // Outcomes indexed by display id.
    std::map<std::string, const JobOutcome*> outcome_by_id;
    for (const auto& o : outcomes) {
        if (o.ok && o.job) outcome_by_id[o.job->display_id] = &o;
    }
    bool all_ok = true;
    for (const auto& sheet : p.sheets) {
        std::vector<const ResolvedJob*> included_jobs;
        bool all_present = true;
        for (const auto& j : p.jobs) {
            bool match = false;
            for (const auto& inc : sheet.include) {
                if (glob_match(inc, j.id)) { match = true; break; }
            }
            if (!match) continue;
            if (!outcome_by_id.count(j.display_id)) { all_present = false; }
            included_jobs.push_back(&j);
        }
        if (included_jobs.empty()) {
            add_diag(diags, "warning", "project.sheet.empty",
                     "sheet '" + sheet.id + "' matched no asset frames", "", "", p.manifest_path.string());
            continue;
        }
        if (filtered && !all_present) continue; // keep previous sheet outputs

        std::vector<SheetFrame> sfs;
        for (const auto* j : included_jobs) {
            auto it = outcome_by_id.find(j->display_id);
            if (it == outcome_by_id.end()) continue;
            const JobOutcome& o = *it->second;
            for (const auto& f : o.frames) {
                SheetFrame sf;
                sf.outcome = &o;
                sf.frame = &f;
                sf.display_id = j->display_id;
                sf.family = j->family;
                sf.style = j->style_name;
                sf.loop = o.loop;
                sf.pivot_x = j->pivot_x;
                sf.pivot_y = j->pivot_y;
                if (o.entry.contains("collision") && o.entry["collision"].is_array()) {
                    sf.collision = o.entry["collision"];
                }
                if (o.entry.contains("tags") && o.entry["tags"].is_array()) {
                    for (const auto& t : o.entry["tags"]) {
                        if (t.is_string()) sf.tags.push_back(t.get<std::string>());
                    }
                }
                sfs.push_back(sf);
            }
        }
        if (sfs.empty()) continue;
        const int fw = sfs.front().frame->width;
        const int fh = sfs.front().frame->height;
        bool uniform = true;
        for (const auto& sf : sfs) {
            if (sf.frame->width != fw || sf.frame->height != fh) {
                add_diag(diags, "error", "sheet.frame.size-mismatch",
                         "sheet '" + sheet.id + "' mixes frame sizes (" +
                         std::to_string(fw) + "x" + std::to_string(fh) + " vs " +
                         std::to_string(sf.frame->width) + "x" + std::to_string(sf.frame->height) + ")",
                         "Only include assets with identical resolved size in one sheet",
                         "", p.manifest_path.string());
                build_ok = false;
                all_ok = false;
                uniform = false;
                break;
            }
        }
        if (!uniform) continue;

        std::vector<std::unique_ptr<Surface>> surfaces;
        bool surfaces_ok = true;
        for (const auto& sf : sfs) {
            const fs::path abs = env.staging / sf.frame->path;
            auto img = backend.load_image(abs.string());
            if (!img) {
                add_diag(diags, "error", "sheet.load-failed",
                         "cannot load frame '" + sf.frame->path + "' for sheet '" + sheet.id + "': " +
                         img.error().message, "", "", p.manifest_path.string());
                build_ok = false;
                all_ok = false;
                surfaces_ok = false;
                break;
            }
            surfaces.push_back(std::move(*img));
        }
        if (!surfaces_ok) continue;

        const int padding = sheet.has_padding ? sheet.padding : p.default_padding;
        SpriteSheetPacker packer(backend, padding);
        auto packed = packer.pack(surfaces, sheet.cols);
        if (!packed) {
            add_diag(diags, "error", "sheet.pack-failed",
                     "sheet '" + sheet.id + "' packing failed: " + packed.error().message,
                     "", "", p.manifest_path.string());
            build_ok = false;
            all_ok = false;
            continue;
        }
        const std::string base = "_sheets/" + sheet.atlas;
        const std::string img_rel = base + ".png";
        const fs::path img_abs = env.staging / img_rel;
        std::error_code ec;
        fs::create_directories(img_abs.parent_path(), ec);
        auto save = backend.save_image(*packed->surface, img_abs.string(), "png");
        if (!save) {
            add_diag(diags, "error", "project.io.write",
                     "cannot write sheet image '" + img_rel + "': " + save.error().message,
                     "", "", p.manifest_path.string());
            build_ok = false;
            all_ok = false;
            continue;
        }

        json sheet_out = json::object();
        sheet_out["id"] = sheet.id;
        sheet_out["image"] = img_rel;
        sheet_out["atlas"] = sheet.atlas;
        sheet_out["width"] = packed->surface->width;
        sheet_out["height"] = packed->surface->height;
        sheet_out["frameCount"] = static_cast<int>(sfs.size());
        sheet_out["columns"] = packed->columns;
        sheet_out["rows"] = packed->rows;
        sheets_report.push_back(sheet_out);

        // Animation groups are needed by every atlas flavour, so build them once.
        struct AnimGroup { std::string name; std::vector<int> indices; double fps = 12.0; bool loop = true; };
        std::vector<AnimGroup> groups;
        {
            std::map<std::string, std::size_t> group_index;
            for (std::size_t i = 0; i < sfs.size(); ++i) {
                const auto& sf = sfs[i];
                const std::string gname = animation_group_name(sf);
                auto git = group_index.find(gname);
                if (git == group_index.end()) {
                    AnimGroup g;
                    g.name = gname;
                    g.fps = sheet.has_fps ? sheet.fps
                           : (sf.frame->duration > 0 ? 1000.0 / sf.frame->duration : 12.0);
                    g.loop = sf.loop;
                    g.indices.push_back(static_cast<int>(i));
                    group_index[gname] = groups.size();
                    groups.push_back(std::move(g));
                } else {
                    groups[git->second].indices.push_back(static_cast<int>(i));
                }
            }
        }

        const bool want_generic = do_atlas &&
            std::find(sheet.meta.begin(), sheet.meta.end(), "generic") != sheet.meta.end();
        if (want_generic) {
            json atlas = json::object();
            atlas["schema"] = "pml.atlas/1";
            atlas["name"] = sheet.id;
            atlas["image"] = sheet.atlas + ".png";
            atlas["width"] = packed->surface->width;
            atlas["height"] = packed->surface->height;
            // uniform style if all share one
            std::string first_style = sfs.front().style;
            bool same_style = true;
            for (const auto& sf : sfs) if (sf.style != first_style) same_style = false;
            if (same_style) atlas["style"] = first_style;
            json src_assets = json::array();
            std::set<std::string> seen_assets;
            for (const auto& sf : sfs) {
                if (seen_assets.insert(sf.display_id).second) src_assets.push_back(sf.display_id);
            }
            atlas["sourceAssets"] = src_assets;

            json frames = json::array();
            json animations = json::array();
            for (std::size_t i = 0; i < sfs.size(); ++i) {
                const auto& sf = sfs[i];
                const auto& pf = packed->frames[i];
                json fj = json::object();
                fj["name"] = sf.frame->name;
                fj["asset"] = sf.display_id;
                fj["x"] = pf.x;
                fj["y"] = pf.y;
                fj["w"] = pf.width;
                fj["h"] = pf.height;
                fj["pivot"] = json::array({sf.pivot_x, sf.pivot_y});
                if (!sf.frame->state.empty()) fj["state"] = sf.frame->state;
                if (!sf.frame->direction.empty()) fj["direction"] = sf.frame->direction;
                fj["duration"] = sf.frame->duration;
                if (!sf.collision.empty()) fj["collision"] = sf.collision;
                if (!sf.tags.empty()) fj["tags"] = sf.tags;
                frames.push_back(fj);
            }
            for (const auto& g : groups) {
                json aj = json::object();
                aj["name"] = g.name;
                aj["frames"] = g.indices;
                aj["fps"] = g.fps;
                aj["loop"] = g.loop;
                aj["direction"] = "forward";
                animations.push_back(aj);
            }
            atlas["frames"] = frames;
            atlas["animations"] = animations;
            const std::string atlas_rel = base + ".atlas.json";
            if (!write_text_file(env.staging / atlas_rel, atlas.dump(2) + "\n")) {
                add_diag(diags, "error", "project.io.write", "cannot write '" + atlas_rel + "'",
                         "", "", p.manifest_path.string());
                build_ok = false;
                all_ok = false;
            }
        }

        if (do_godot || do_texturepacker) {
            ExportSheet ex;
            ex.id = sheet.id;
            ex.image_rel = img_rel;
            ex.width = packed->surface->width;
            ex.height = packed->surface->height;
            ex.columns = packed->columns;
            ex.rows = packed->rows;
            ex.frames.reserve(sfs.size());
            for (std::size_t i = 0; i < sfs.size(); ++i) {
                const auto& sf = sfs[i];
                const auto& pf = packed->frames[i];
                ExportFrame ef;
                ef.name = sf.frame->name;
                ef.asset = sf.display_id;
                ef.state = sf.frame->state;
                ef.direction = sf.frame->direction;
                ef.x = pf.x;
                ef.y = pf.y;
                ef.w = pf.width;
                ef.h = pf.height;
                ef.pivot_x = sf.pivot_x;
                ef.pivot_y = sf.pivot_y;
                ef.duration_ms = sf.frame->duration;
                ef.collision = sf.collision;
                ef.tags = sf.tags;
                ex.frames.push_back(std::move(ef));
            }
            for (const auto& g : groups) {
                ExportAnimation ea;
                ea.name = g.name;
                ea.frames = g.indices;
                ea.fps = g.fps;
                ea.loop = g.loop;
                ex.animations.push_back(std::move(ea));
            }
            if (do_texturepacker) {
                const std::string tp_rel = base + ".texturepacker.json";
                if (!write_text_file(env.staging / tp_rel, write_texturepacker_json(ex))) {
                    add_diag(diags, "error", "project.io.write", "cannot write '" + tp_rel + "'",
                             "", "", p.manifest_path.string());
                    build_ok = false;
                    all_ok = false;
                }
            }
            if (do_godot) {
                const std::string gd_rel = base + ".godot.tres";
                if (!write_text_file(env.staging / gd_rel, write_godot_spriteframes(ex))) {
                    add_diag(diags, "error", "project.io.write", "cannot write '" + gd_rel + "'",
                             "", "", p.manifest_path.string());
                    build_ok = false;
                    all_ok = false;
                }
            }
        }

        if (do_aseprite) {
            SpriteSheet aseep;
            aseep.surface = std::move(packed->surface);
            aseep.frame_width = packed->frame_width;
            aseep.frame_height = packed->frame_height;
            aseep.columns = packed->columns;
            aseep.rows = packed->rows;
            for (std::size_t i = 0; i < packed->frames.size(); ++i) {
                SpriteSheetFrame sf{nullptr, packed->frames[i].x, packed->frames[i].y,
                                    packed->frames[i].width, packed->frames[i].height};
                aseep.frames.push_back(sf);
            }
            AsepriteMeta meta;
            meta.image = sheet.atlas + ".png";
            meta.layer_name = sheet.id;
            meta.frame_width = packed->frame_width;
            meta.frame_height = packed->frame_height;
            meta.columns = packed->columns;
            meta.rows = packed->rows;
            double fps = sheet.has_fps ? sheet.fps : (sfs.front().frame->duration > 0
                                                      ? 1000.0 / sfs.front().frame->duration : 10.0);
            if (fps <= 0) fps = 10.0;
            meta.frame_duration_ms = std::max(1, static_cast<int>(std::lround(1000.0 / fps)));
            // Tags from animation groups (consecutive frame ranges).
            std::size_t idx = 0;
            while (idx < sfs.size()) {
                const std::string gname = animation_group_name(sfs[idx]);
                std::size_t end = idx;
                while (end + 1 < sfs.size() && animation_group_name(sfs[end + 1]) == gname) ++end;
                AsepriteFrameTag tag;
                tag.name = gname;
                tag.from = static_cast<int>(idx);
                tag.to = static_cast<int>(end);
                tag.direction = "forward";
                meta.frame_tags.push_back(std::move(tag));
                idx = end + 1;
            }
            const std::string ase_rel = base + ".aseprite.json";
            if (!write_text_file(env.staging / ase_rel, write_aseprite_json(aseep, meta))) {
                add_diag(diags, "error", "project.io.write", "cannot write '" + ase_rel + "'",
                         "", "", p.manifest_path.string());
                build_ok = false;
                all_ok = false;
            }
        }
    }
    return all_ok;
}

// ==========================================================================================================================================================================================================================================═
// Contact sheets
// ==========================================================================================================================================================================================================================================═

void draw_rect(RenderBackend& backend, Surface& surface, double x, double y, double w, double h,
               const std::string& fill) {
    Params params;
    params.set(ParamKey::x, Value(x));
    params.set(ParamKey::y, Value(y));
    params.set(ParamKey::w, Value(w));
    params.set(ParamKey::h, Value(h));
    GraphicObject obj(ShapeType::Rect, std::move(params), fill, std::nullopt, 0.0);
    backend.draw(surface, obj);
}

void draw_text(RenderBackend& backend, Surface& surface, double x, double y, const std::string& text,
               double font_size, const std::string& fill) {
    Params params;
    params.set(ParamKey::x, Value(x));
    params.set(ParamKey::y, Value(y));
    params.set(ParamKey::text, Value(text));
    params.set(ParamKey::font_size, Value(font_size));
    GraphicObject obj(ShapeType::Text, std::move(params), fill, std::nullopt, 1.0);
    backend.draw(surface, obj);
}

void draw_image(RenderBackend& backend, Surface& surface, const std::string& path, double x,
                double y, double w, double h) {
    Params params;
    params.set(ParamKey::src, Value(path));
    params.set(ParamKey::x, Value(x));
    params.set(ParamKey::y, Value(y));
    params.set(ParamKey::w, Value(w));
    params.set(ParamKey::h, Value(h));
    GraphicObject obj(ShapeType::Image, std::move(params));
    backend.draw(surface, obj);
}

int estimate_text_width(const std::string& text, double font_size) {
    double units = 0.0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c & 0xC0) == 0x80) continue;  // UTF-8 continuation byte
        units += (c < 0x80) ? 0.56 : 1.0;  // CJK / wide glyphs are roughly square
    }
    return static_cast<int>(std::ceil(units * font_size));
}

bool build_contact_sheets(RenderEnv& env, const std::vector<JobOutcome>& outcomes,
                          const std::string& only_family, int scale, const std::string& background,
                          std::vector<std::string>& previews,
                          std::vector<ProjectDiagnostic>& diags) {
    if (scale != 1 && scale != 2 && scale != 4) {
        add_diag(diags, "error", "project.schema.invalid",
                 "preview scale must be 1, 2 or 4", "");
        return false;
    }
    // Group success outcomes by family preserving manifest order.
    std::vector<std::string> families;
    std::map<std::string, std::vector<const JobOutcome*>> by_family;
    for (const auto& o : outcomes) {
        if (!o.ok || !o.job) continue;
        if (!only_family.empty() && o.job->family != only_family) continue;
        if (!by_family.count(o.job->family)) families.push_back(o.job->family);
        by_family[o.job->family].push_back(&o);
    }
    if (families.empty()) return true;
    RenderBackend& backend = env.backend;
    bool ok = true;

    for (const auto& fam : families) {
        const auto& list = by_family[fam];
        int max_w = 1, max_h = 1;
        std::vector<std::string> titles;
        std::vector<std::string> subtitles;
        titles.reserve(list.size());
        subtitles.reserve(list.size());
        int max_title_w = 0;
        int max_sub_w = 0;
        const double title_size = scale > 1 ? 16.0 : 12.0;
        const double sub_size = scale > 1 ? 12.0 : 9.0;
        for (const auto* o : list) {
            if (!o->frames.empty()) {
                const int reps = (fam == "tiles") ? 3 : 1;
                max_w = std::max(max_w, o->frames.front().width * reps);
                max_h = std::max(max_h, o->frames.front().height * reps);
            }
            std::string sub = o->job->style_name + " · seed " + std::to_string(o->job->seed) +
                              " · " + std::to_string(o->job->width) + "x" +
                              std::to_string(o->job->height);
            if (!o->job->template_name.empty()) sub = o->job->template_name + " · " + sub;
            if (fam == "tiles") sub += " · 3x3 tiled";
            titles.push_back(o->job->display_id);
            subtitles.push_back(std::move(sub));
            max_title_w = std::max(max_title_w, estimate_text_width(titles.back(), title_size));
            max_sub_w = std::max(max_sub_w, estimate_text_width(subtitles.back(), sub_size));
        }
        const int pad = 12;
        const int label_h = static_cast<int>(title_size + sub_size) + 14;
        const int img_w = max_w * scale;
        const int img_h = max_h * scale;
        const int gutter = 8;
        const int text_w = std::max(max_title_w, max_sub_w);
        const int cell_w = std::max(img_w + pad * 2, text_w + pad * 2) + gutter;
        const int cell_h = img_h + pad * 2 + label_h + gutter;
        const int cols = std::min<int>(4, static_cast<int>(list.size()));
        const int rows = (static_cast<int>(list.size()) + cols - 1) / cols;
        const int header_h = 34;
        const int sheet_w = cols * cell_w;
        const int sheet_h = header_h + rows * cell_h;

        std::uint32_t bg = 0xFFF0F0F0;
        std::uint32_t checker_a = 0, checker_b = 0;
        std::string text_color = "#1a2230";
        std::string sub_color = "#5b6472";
        std::string card_fill = "#ffffff";
        std::string card_edge = "#e2e4e8";
        if (background == "theme") {
            bg = 0xFFF2F2F2;
        } else if (background == "white") {
            bg = 0xFFFFFFFF;
            card_edge = "#eceef1";
        } else if (background == "black") {
            bg = 0xFF15171C;
            text_color = "#e8e8e8";
            sub_color = "#9aa3b2";
            card_fill = "#1d2027";
            card_edge = "#2c313b";
        } else if (background == "checker" || background.empty()) {
            checker_a = 0xFFECECEC;
            checker_b = 0xFFD8D8D8;
            bg = checker_a;
        } else {
            add_diag(diags, "error", "project.schema.invalid",
                     "preview background must be checker/theme/white/black");
            return false;
        }

        auto surface = backend.create_surface(sheet_w, sheet_h, bg);
        if (!surface) {
            add_diag(diags, "error", "project.io.write", "failed to create contact sheet surface");
            ok = false;
            continue;
        }
        if (checker_a != 0) {
            const int cell = 16 * (scale > 1 ? 2 : 1);
            for (int y = header_h; y < sheet_h; y += cell) {
                for (int x = 0; x < sheet_w; x += cell) {
                    if (((x / cell) + (y / cell)) % 2 == 0) continue;
                    draw_rect(backend, *surface, x, y, std::min(cell, sheet_w - x),
                              std::min(cell, sheet_h - y), "#d8d8d8");
                }
            }
        }
        const std::string header = fam + " · " + std::to_string(list.size()) + " outputs · " +
                                   std::to_string(scale) + "x · " + (background.empty() ? "checker" : background);
        draw_text(backend, *surface, 16, 10, header, 15.0, text_color);
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto* o = list[i];
            if (o->frames.empty()) continue;
            // Animated outputs are represented by their middle frame, which is
            // far more informative on a contact sheet than the first one.
            const BuiltFrame& f = o->frames.size() > 1 ? o->frames[o->frames.size() / 2]
                                                      : o->frames.front();
            const int col = static_cast<int>(i) % cols;
            const int row = static_cast<int>(i) / cols;
            const int cell_x = col * cell_w;
            const int cell_y = header_h + row * cell_h;
            const int card_x = cell_x + gutter / 2;
            const int card_y = cell_y + gutter / 2;
            const int card_w = cell_w - gutter;
            const int card_h = cell_h - gutter;
            draw_rect(backend, *surface, card_x, card_y, card_w, 1, card_edge);
            draw_rect(backend, *surface, card_x, card_y + card_h - 1, card_w, 1, card_edge);
            draw_rect(backend, *surface, card_x, card_y, 1, card_h, card_edge);
            draw_rect(backend, *surface, card_x + card_w - 1, card_y, 1, card_h, card_edge);
            if (background != "checker" && !background.empty()) {
                draw_rect(backend, *surface, card_x + 1, card_y + 1, card_w - 2, card_h - 2, card_fill);
            }
            const int ix = cell_x + (cell_w - f.width * scale) / 2;
            const int iy = cell_y + pad + (img_h - f.height * scale);
            const fs::path abs = env.staging / f.path;
            if (fam == "tiles") {
                // Terrain tiles are reviewed as a 3x3 patch so seams are visible.
                const int ts = 1;
                const int tw = f.width * ts;
                const int th = f.height * ts;
                const int tx0 = cell_x + (cell_w - tw * 3) / 2;
                const int ty0 = cell_y + pad + (img_h - th * 3) / 2;
                for (int ty = 0; ty < 3; ++ty) {
                    for (int tx = 0; tx < 3; ++tx) {
                        draw_image(backend, *surface, abs.string(), tx0 + tx * tw, ty0 + ty * th,
                                   tw, th);
                    }
                }
            } else {
                draw_image(backend, *surface, abs.string(), ix, iy, f.width * scale, f.height * scale);
            }
            const int text_y = cell_y + pad + img_h;
            draw_text(backend, *surface, cell_x + pad, text_y + title_size, titles[i], title_size,
                      text_color);
            draw_text(backend, *surface, cell_x + pad, text_y + label_h - 4, subtitles[i],
                      sub_size, sub_color);
        }
        const std::string rel = "_preview/contact-" + fam + ".png";
        const fs::path abs = env.staging / rel;
        std::error_code ec;
        fs::create_directories(abs.parent_path(), ec);
        auto sr = backend.save_image(*surface, abs.string(), "png");
        if (!sr) {
            add_diag(diags, "error", "project.io.write",
                     "failed to write contact sheet '" + rel + "': " + sr.error().message);
            ok = false;
            continue;
        }
        previews.push_back(rel);
    }
    return ok;
}

// ==========================================================================================================================================================================================================================================═
// Cache ledger helpers
// ==========================================================================================================================================================================═

// ==========================================================================================================================================================================================================================================═
// Animation strips — one row per animated asset, every frame left to right.
// Contact sheets show a single representative frame; strips make the motion
// (and the loop seams / duplicate frames the rules report) reviewable at a glance.
// ==========================================================================================================================================================================================================================================═

bool build_animation_strips(RenderEnv& env, const std::vector<JobOutcome>& outcomes, int scale,
                            const std::string& background, std::vector<std::string>& previews,
                            std::vector<ProjectDiagnostic>& diags) {
    RenderBackend& backend = env.backend;
    std::map<std::string, std::vector<const JobOutcome*>> by_family;
    for (const auto& o : outcomes) {
        if (!o.job || o.frames.size() < 2) continue;
        by_family[o.job->family].push_back(&o);
    }
    bool ok = true;
    for (const auto& [fam, list] : by_family) {
        // Long sequences would produce unusable wide images at 4x; keep them at 1x.
        std::size_t total_frames = 0;
        for (const auto* o : list) total_frames += o->frames.size();
        const int fam_scale = total_frames > 16 ? 1 : scale;
        std::uint32_t bg = 0xFFFFFFFF;
        std::string text_color = "#1a2230", sub_color = "#5b6472", row_fill = "#f7f8fa";
        bool checker = false;
        if (background == "black") {
            bg = 0xFF15171C;
            text_color = "#e8e8e8";
            sub_color = "#9aa3b2";
            row_fill = "#1d2027";
        } else if (background == "checker" || background.empty()) {
            bg = 0xFFF0F0F0;
            row_fill = "#ffffff";
            checker = true;
        }

        const int label_w = 190;
        const int pad = 8;
        const int gap = 4;
        const int header_h = 30;
        int sheet_w = label_w;
        int sheet_h = header_h + pad;
        for (const auto* o : list) {
            int row_w = label_w;
            int row_h = 0;
            for (const auto& f : o->frames) {
                row_w += f.width * fam_scale + gap;
                row_h = std::max(row_h, f.height * fam_scale);
            }
            sheet_w = std::max(sheet_w, row_w + pad);
            sheet_h += row_h + pad * 2;
        }
        auto surface = backend.create_surface(sheet_w, sheet_h, bg);
        if (!surface) {
            add_diag(diags, "error", "project.io.write", "failed to create animation strip surface");
            ok = false;
            continue;
        }
        if (checker) {
            const int cell = 16 * (fam_scale > 1 ? 2 : 1);
            for (int y = header_h; y < sheet_h; y += cell) {
                for (int x = 0; x < sheet_w; x += cell) {
                    if (((x / cell) + (y / cell)) % 2 == 0) continue;
                    draw_rect(backend, *surface, x, y, std::min(cell, sheet_w - x),
                              std::min(cell, sheet_h - y), "#d8d8d8");
                }
            }
        }
        draw_text(backend, *surface, 12, 8,
                  fam + " animation strip · " + std::to_string(list.size()) + " asset(s) · " +
                      std::to_string(fam_scale) + "x · every frame",
                  13.0, text_color);
        int y = header_h + pad;
        for (const auto* o : list) {
            int row_h = 0;
            for (const auto& f : o->frames) row_h = std::max(row_h, f.height * fam_scale);
            draw_rect(backend, *surface, 2, y, sheet_w - 4, row_h + pad * 2, row_fill);
            draw_text(backend, *surface, 10, y + pad + 10, o->job->display_id, 11.0, text_color);
            draw_text(backend, *surface, 10, y + pad + 26,
                      std::to_string(o->frames.size()) + " frames · " +
                          (o->loop ? "loop" : "one-shot"),
                      9.0, sub_color);
            int x = label_w;
            int frame_idx = 0;
            for (const auto& f : o->frames) {
                const int fw = f.width * fam_scale;
                const int fh = f.height * fam_scale;
                draw_text(backend, *surface, x + 2, y + pad + 8, std::to_string(frame_idx), 8.0,
                          sub_color);
                draw_image(backend, *surface, (env.staging / f.path).string(), x, y + pad + 16,
                           fw, fh);
                x += fw + gap;
                ++frame_idx;
            }
            y += row_h + pad * 2;
        }
        const std::string rel = "_preview/strip-" + fam + ".png";
        const fs::path abs = env.staging / rel;
        std::error_code ec;
        fs::create_directories(abs.parent_path(), ec);
        auto sr = backend.save_image(*surface, abs.string(), "png");
        if (!sr) {
            add_diag(diags, "error", "project.io.write",
                     "failed to write animation strip '" + rel + "': " + sr.error().message);
            ok = false;
            continue;
        }
        previews.push_back(rel);
    }
    return ok;
}

json read_ledger(const fs::path& out_root) {
    const fs::path ledger_path = out_root / ".cache" / "ledger.json";
    json ledger;
    std::string err;
    if (read_json_file(ledger_path, ledger, err) && ledger.is_object()) {
        if (!ledger.contains("entries") || !ledger["entries"].is_object()) {
            ledger["entries"] = json::object();
        }
        return ledger;
    }
    return json{{"schema", "pml.cache/1"}, {"entries", json::object()}};
}

bool cache_entry_valid(const json& entry, const fs::path& out_root) {
    if (!entry.is_object() || !entry.contains("outputs") || !entry["outputs"].is_array()) return false;
    for (const auto& o : entry["outputs"]) {
        if (!o.is_object() || !o.contains("path") || !o["path"].is_string()) return false;
        const std::string rel = o["path"].get<std::string>();
        if (!is_safe_output_path(rel)) return false;
        const fs::path abs = (out_root / rel).lexically_normal();
        if (!path_inside(abs, out_root)) return false;
        std::error_code ec;
        if (!fs::exists(abs, ec)) return false;
        if (o.contains("hash") && o["hash"].is_string()) {
            const std::string expected = o["hash"].get<std::string>();
            if (expected.rfind("sha256:", 0) == 0) {
                if ("sha256:" + sha256_file(abs) != expected) return false;
            }
        }
    }
    return true;
}

bool copy_file_staged(const fs::path& src_root, const std::string& rel, const fs::path& staging) {
    const fs::path src = (src_root / rel).lexically_normal();
    const fs::path dst = (staging / rel).lexically_normal();
    std::error_code ec;
    if (!path_inside(dst, staging)) return false;
    fs::create_directories(dst.parent_path(), ec);
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

double elapsed_ms(std::chrono::steady_clock::time_point start) {
    const auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - start).count();
}

} // namespace

// ==========================================================================================================================================================================================================================================═
// Main build implementation
// ==========================================================================================================================================================================================================================================═

ProjectBuildResult build_project_impl(const ProjectBuildOptions& options) {
    const auto start_time = std::chrono::steady_clock::now();
    ProjectBuildResult result;
    auto& diags = result.diagnostics;

    LoadedProject p;
    const bool loaded = load_project(options.manifest, diags, p);
    result.out_dir = p.out_dir.string();

    // ---- Validate first (even when the manifest has errors, report them) ----
    auto build_validation_json = [&]() {
        json v = json::object();
        int errors = 0, warnings = 0;
        for (const auto& d : diags) {
            if (d.severity == "error") ++errors;
            else if (d.severity == "warning") ++warnings;
        }
        v["schema"] = "pml.validate/1";
        v["success"] = errors == 0 && (!options.strict || warnings == 0);
        v["project"] = p.name;
        v["errors"] = errors;
        v["warnings"] = warnings;
        v["diagnostics"] = json::array();
        for (const auto& d : diags) v["diagnostics"].push_back(d.to_json());
        return v;
    };

    if (!loaded || has_errors(diags)) {
        result.success = false;
        result.exit_code = exit_code_for(diags, options.strict);
        result.validation = build_validation_json();
        json report = json::object();
        report["schema"] = "pml.assets/1";
        report["project"] = p.name.empty() ? json(nullptr) : json(p.name);
        report["pmlVersion"] = kVersion;
        report["success"] = false;
        report["out"] = result.out_dir;
        report["assets"] = json::array();
        report["sheets"] = json::array();
        report["diagnostics"] = json::array();
        for (const auto& d : diags) report["diagnostics"].push_back(d.to_json());
        report["cache"] = json{{"enabled", !options.no_cache}, {"hits", 0}, {"misses", 0}};
        report["timing"] = json{{"durationMs", elapsed_ms(start_time)}};
        result.report = std::move(report);
        return result;
    }

    const fs::path out_root = fs::path(effective_out_root(p, options.out_dir)).lexically_normal();
    result.out_dir = out_root.string();
    const fs::path staging = out_root.parent_path() / (out_root.filename().string() + ".staging");
    std::error_code ec;
    fs::create_directories(out_root.parent_path(), ec);
    fs::remove_all(staging, ec);
    fs::create_directories(staging, ec);
    if (ec) {
        add_diag(diags, "error", "project.io.write",
                 "cannot create staging directory " + staging.string() + ": " + ec.message());
        result.success = false;
        result.exit_code = exit_code_for(diags, options.strict);
        result.validation = build_validation_json();
        return result;
    }

    // Carry over previous output tree (unaffected assets, sheets, previews, cache).
    const auto jobs_start = std::chrono::steady_clock::now();
    double jobs_ms = 0, sheets_ms = 0, previews_ms = 0;
    if (fs::is_directory(out_root, ec)) {
        fs::copy(out_root, staging, fs::copy_options::recursive |
                                      fs::copy_options::overwrite_existing, ec);
        if (ec) {
            add_diag(diags, "error", "project.io.write",
                     "cannot seed staging from existing output: " + ec.message());
            fs::remove_all(staging, ec);
            result.success = false;
            result.exit_code = exit_code_for(diags, options.strict);
            result.validation = build_validation_json();
            return result;
        }
    }

    RenderBackend& backend = BackendRegistry::instance().active();
    const std::string backend_name = backend.info().name;
    json ledger = read_ledger(out_root);
    json new_entries = json::object();

    std::set<std::string> claimed_paths;
    std::map<std::string, std::string> claimed_by;
    std::mutex claim_mutex;
    RenderEnv env{backend, p, staging, claimed_paths, claimed_by, options.rules, &claim_mutex};
    // Any file already present in staging from previous build belongs to previous owners;
    // only collision between jobs in this build is tracked via claimed_paths.

    const auto jobs = filter_jobs(p, options.filter);
    bool filtered = !options.filter.empty();
    if (filtered && jobs.empty()) {
        add_diag(diags, "error", "project.filter.empty",
                 "filter '" + options.filter + "' matched no assets", "", "", p.manifest_path.string());
    }

    json assets_report = json::array();
    std::vector<JobOutcome> outcomes;
    outcomes.reserve(jobs.size());
    int hits = 0, misses = 0;
    bool build_ok = true;
    std::vector<ProjectDiagnostic> build_diags;

    // Resolve each distinct (style, overrides) once up front. Spinning up a
    // PMLRuntime per asset only to read the effective tokens back was the single
    // largest fixed cost of a cold batch build; the pack does not depend on the
    // asset, so one resolution serves every asset sharing the key.
    std::map<std::string, StylePack> eff_packs;
    std::map<std::string, std::string> eff_pack_errors;
    std::vector<std::string> eff_keys;
    eff_keys.reserve(jobs.size());
    for (const auto* job : jobs) {
        const std::string key = job->style_name + "\n" + pd::canonical_json(job->style_overrides);
        eff_keys.push_back(key);
        if (eff_packs.count(key) || eff_pack_errors.count(key)) continue;
        StylePack pack;
        std::string err;
        PMLRuntime rt;
        PMLContextScope scope(rt.context());
        std::string serr;
        if (!load_project_styles(rt, p, serr)) {
            err = serr;
        } else {
            auto bind = begin_asset_binding(job->id, job->variant_id, job->seed, job->style_name,
                                            job->style_overrides, job->width, job->height);
            if (!bind) {
                err = bind.error().message;
            } else {
                const auto& b = current_asset_binding();
                if (b.effective_pack) pack = *b.effective_pack;
            }
            end_asset_binding();
        }
        if (err.empty() && !pack.name.empty()) {
            eff_packs[key] = std::move(pack);
        } else {
            eff_pack_errors[key] = err.empty() ? "style pack resolved to nothing" : err;
        }
    }

    // One asset's worth of results, produced on any thread.
    struct JobWork {
        bool ok = false;
        bool cache_hit = false;
        JobOutcome outcome;
        std::vector<ProjectDiagnostic> diags;
        std::string cache_key;
        std::string style_hash;
    };

    // Cache entries are read-only during the job phase; a snapshot keeps every
    // worker off the shared `ledger` object (nlohmann::json::operator[] inserts
    // on a missing key, so a concurrent miss would mutate the tree).
    const json ledger_entries = [&]() {
        if (!ledger.is_object()) return json::object();
        auto it = ledger.find("entries");
        if (it == ledger.end() || !it->is_object()) return json::object();
        return *it;
    }();

    auto run_one = [&](std::size_t idx, RenderBackend& worker_backend) -> JobWork {
        const ResolvedJob* job = jobs[idx];
        JobWork w;
        const std::string& key = eff_keys[idx];
        auto pe = eff_pack_errors.find(key);
        if (pe != eff_pack_errors.end()) {
            add_diag(w.diags, "error", normalize_code(pe->second, "style.schema.invalid"),
                     "asset '" + job->display_id + "': " + pe->second, "", job->id,
                     p.manifest_path.string());
            w.outcome.job = job;
            w.outcome.status = "failed";
            w.outcome.entry = json{{"id", job->id},
                                   {"family", job->family},
                                   {"style", job->style_name},
                                   {"seed", job->seed},
                                   {"status", "failed"},
                                   {"outputs", json::array()}};
            if (!job->variant_id.empty()) w.outcome.entry["variant"] = job->variant_id;
            return w;
        }
        const StylePack& eff_pack = eff_packs[key];
        const std::string cache_key =
            compute_cache_key(p, *job, eff_pack, backend_name, w.style_hash);
        w.cache_key = cache_key;

        // ---- Cache lookup ----
        if (!options.no_cache) {
            auto ce_it = ledger_entries.find(cache_key);
            if (ce_it != ledger_entries.end() && cache_entry_valid(*ce_it, out_root)) {
                const json& ce = *ce_it;
                bool copied = true;
                for (const auto& o : ce["outputs"]) {
                    if (o.value("role", "") == "image" || o.value("role", "") == "other") {
                        if (!copy_file_staged(out_root, o["path"].get<std::string>(), staging)) {
                            copied = false;
                            break;
                        }
                    }
                }
                if (copied) {
                    JobOutcome oc;
                    oc.job = job;
                    oc.status = "cached";
                    oc.ok = true;
                    oc.entry = ce;
                    oc.entry["status"] = "cached";
                    oc.entry["cacheKey"] = cache_key;
                    if (!oc.entry.contains("styleHash")) oc.entry["styleHash"] = w.style_hash;
                    // Reconstruct frames from entry.frames
                    if (oc.entry.contains("frames") && oc.entry["frames"].is_array()) {
                        for (const auto& fj : oc.entry["frames"]) {
                            BuiltFrame bf;
                            bf.path = fj.value("path", "");
                            if (fj.contains("rect") && fj["rect"].is_object()) {
                                bf.width = fj["rect"].value("w", 0);
                                bf.height = fj["rect"].value("h", 0);
                            }
                            bf.name = fj.value("name", bf.path);
                            bf.state = fj.value("state", "");
                            bf.direction = fj.value("direction", "");
                            bf.duration = fj.value("duration", 100.0);
                            if (!bf.path.empty()) oc.frames.push_back(std::move(bf));
                        }
                    }
                    oc.loop = oc.entry.value("loop", true);
                    for (const auto& o : oc.entry["outputs"]) {
                        std::string owner;
                        claim_output(env, o.value("path", ""), job->display_id, owner);
                    }
                    w.ok = true;
                    w.cache_hit = true;
                    w.outcome = std::move(oc);
                    return w;
                }
            }
        }

        // ---- Execute job ----
        RenderEnv local{worker_backend, p, staging, claimed_paths, claimed_by, options.rules,
                        &claim_mutex};
        const auto job_start = std::chrono::steady_clock::now();
        JobResultInternal jr = job->tmpl ? run_template_job(local, *job, eff_pack)
                                        : run_source_job(local, *job, eff_pack);
        jr.outcome.entry["cacheKey"] = cache_key;
        jr.outcome.entry["styleHash"] = w.style_hash;
        jr.outcome.entry["durationMs"] = elapsed_ms(job_start);
        w.ok = jr.ok;
        w.diags = std::move(jr.diags);
        w.outcome = std::move(jr.outcome);
        return w;
    };

    // Parallel workers, each with its own backend instance.
    //
    // The renderer keeps its per-build state in PMLContext (thread_local), but a
    // backend instance owns mutable shader caches that are not synchronised, so
    // one backend per worker is the isolation boundary. Everything else a job
    // touches is either per-job (runtime, surface, staging path) or guarded by
    // claim_mutex. A worker exception becomes a job diagnostic instead of
    // escaping the thread (which would abort the process).
    const int workers = std::max(
        1, std::min<int>(std::max(1, options.jobs), static_cast<int>(jobs.size())));
    std::vector<JobWork> works(jobs.size());
    auto fail_work = [&](std::size_t idx, std::string message) -> JobWork {
        const ResolvedJob* job = jobs[idx];
        JobWork w;
        add_diag(w.diags, "error", "render.error",
                 "asset '" + job->display_id + "' failed on a worker thread: " + message,
                 "Re-run with --jobs 1 and report the asset id if this persists", job->id,
                 p.manifest_path.string());
        w.outcome.job = job;
        w.outcome.status = "failed";
        w.outcome.entry = json{{"id", job->id},
                               {"family", job->family},
                               {"style", job->style_name},
                               {"seed", job->seed},
                               {"status", "failed"},
                               {"outputs", json::array()}};
        if (!job->variant_id.empty()) w.outcome.entry["variant"] = job->variant_id;
        return w;
    };
    auto run_guarded = [&](std::size_t idx, RenderBackend& worker_backend) {
        try {
            works[idx] = run_one(idx, worker_backend);
        } catch (const std::exception& e) {
            works[idx] = fail_work(idx, std::string(e.what()));
        } catch (...) {
            works[idx] = fail_work(idx, "unknown exception");
        }
    };

    if (workers <= 1) {
        for (std::size_t i = 0; i < jobs.size(); ++i) {
            run_guarded(i, backend);
        }
    } else {
        std::vector<std::unique_ptr<RenderBackend>> worker_backends(static_cast<std::size_t>(workers));
        // Slot 0 reuses the active backend: it is the one already resolved for
        // the cache key and the build report.
        for (int slot = 1; slot < workers; ++slot) {
            worker_backends[static_cast<std::size_t>(slot)] =
                BackendRegistry::instance().create(backend_name);
            if (!worker_backends[static_cast<std::size_t>(slot)]) {
                add_diag(build_diags, "warning", "project.jobs.fallback",
                         "cannot create a second '" + backend_name +
                             "' backend; building sequentially",
                         "Install a backend that supports isolated instances", "",
                         p.manifest_path.string());
                for (std::size_t i = 0; i < jobs.size(); ++i) {
                    run_guarded(i, backend);
                }
                break;
            }
        }
        if (worker_backends[1]) {
            std::atomic<std::size_t> next{0};
            auto drain = [&](int slot) {
                RenderBackend& b = worker_backends[static_cast<std::size_t>(slot)]
                                       ? *worker_backends[static_cast<std::size_t>(slot)]
                                       : backend;
                for (;;) {
                    const std::size_t i = next.fetch_add(1, std::memory_order_relaxed);
                    if (i >= jobs.size()) break;
                    run_guarded(i, b);
                }
            };
            std::vector<std::thread> pool;
            pool.reserve(static_cast<std::size_t>(workers - 1));
            for (int slot = 1; slot < workers; ++slot) {
                pool.emplace_back(drain, slot);
            }
            drain(0);
            for (auto& t : pool) t.join();
        }
    }

    // Merge in job order so reports and diagnostics stay deterministic.
    for (std::size_t i = 0; i < works.size(); ++i) {
        JobWork& w = works[i];
        const ResolvedJob* job = jobs[i];
        for (auto& d : w.diags) build_diags.push_back(std::move(d));
        if (!w.ok) build_ok = false;
        JobOutcome oc = std::move(w.outcome);
        oc.job = job;
        oc.ok = w.ok;
        oc.entry["status"] = oc.ok ? (w.cache_hit ? "cached" : "built") : "failed";
        if (w.cache_hit) {
            ++hits;
        } else {
            ++misses;
        }
        if (oc.ok) {
            new_entries[w.cache_key] = oc.entry;
        } else if (ledger["entries"].is_object() && !w.cache_key.empty()) {
            ledger["entries"].erase(w.cache_key);
        }
        outcomes.push_back(std::move(oc));
        assets_report.push_back(outcomes.back().entry);
    }

    // Copy build diagnostics (already have asset ids).
    for (const auto& d : build_diags) diags.push_back(d);
    jobs_ms = elapsed_ms(jobs_start);

    // ---- Golden baseline ----
    std::map<std::string, BaselineEntry> current_golden;
    for (const auto& a : assets_report) {
        if (!a.is_object() || a.value("status", std::string()) == "failed") continue;
        const std::string display = a.value("id", std::string());
        if (!a.contains("outputs") || !a["outputs"].is_array()) continue;
        for (const auto& o : a["outputs"]) {
            const std::string path = o.value("path", std::string());
            if (path.empty()) continue;
            BaselineEntry e;
            e.asset = display;
            const std::string h = o.value("hash", std::string());
            e.sha256 = h.rfind("sha256:", 0) == 0 ? h.substr(7) : h;
            e.width = o.value("width", 0);
            e.height = o.value("height", 0);
            current_golden[path] = std::move(e);
        }
    }
    json golden_report = json{{"mode", options.golden}};
    if (options.golden != "off") {
        Baseline base;
        std::string berr;
        const bool have_baseline = baseline_load(out_root, base, berr);
        if (!berr.empty()) {
            add_diag(diags, "warning", "golden.baseline.invalid", berr,
                     "Delete <out>/.baseline or rerun `pml project baseline`",
                     "", p.manifest_path.string());
        }
        if (options.golden == "update") {
            base.project = p.name;
            base.pml_version = kVersion;
            base.created_at.clear();
            base.entries = current_golden;
            if (baseline_save(staging, base, berr)) {
                golden_report["updated"] = true;
                golden_report["entries"] = current_golden.size();
            } else {
                add_diag(diags, "error", "project.io.write",
                         "cannot write the golden baseline: " + berr, "",
                         "", p.manifest_path.string());
            }
        } else if (have_baseline) {
            const BaselineDiff diff = baseline_compare(base, current_golden);
            for (auto& d : baseline_diagnostics(base, diff, p.manifest_path.string())) {
                diags.push_back(std::move(d));
            }
            golden_report["baseline"] = true;
            golden_report["matched"] = diff.matched;
            golden_report["changed"] = diff.changed.size();
            golden_report["added"] = diff.added.size();
            golden_report["missing"] = diff.missing.size();
        } else {
            golden_report["baseline"] = false;
        }
    }

    // ---- Sheets & previews ----
    json sheets_report = json::array();
    {
        const auto sheets_start = std::chrono::steady_clock::now();
        if (build_ok) {
            bool sheets_ok = build_sheets(env, p, outcomes, sheets_report, filtered, diags, build_ok);
            if (!sheets_ok) build_ok = false;
        }
        sheets_ms = elapsed_ms(sheets_start);
    }
    const auto previews_start = std::chrono::steady_clock::now();
    std::vector<std::string> previews;
    const bool want_contact = std::find(p.exports.begin(), p.exports.end(), "contact-sheet") != p.exports.end();
    // When every asset came from cache the previous previews are already in the
    // output tree; regenerating them costs ~0.6s for zero visual change.
    const bool all_cached = !jobs.empty() && hits == static_cast<int>(jobs.size()) && misses == 0;
    bool reused_previews = false;
    if (all_cached && !options.preview && !options.no_cache) {
        std::set<std::string> families;
        std::set<std::string> animated_families;
        for (const auto& o : outcomes) {
            if (!o.job) continue;
            families.insert(o.job->family);
            if (o.frames.size() > 1) animated_families.insert(o.job->family);
        }
        bool all_present = !families.empty();
        for (const auto& fam : families) {
            const std::string rel = "_preview/contact-" + fam + ".png";
            if (!fs::exists(out_root / rel, ec)) {
                all_present = false;
                break;
            }
        }
        for (const auto& fam : animated_families) {
            const std::string rel = "_preview/strip-" + fam + ".png";
            if (!fs::exists(out_root / rel, ec)) {
                all_present = false;
                break;
            }
        }
        if (all_present) {
            for (const auto& fam : families) previews.push_back("_preview/contact-" + fam + ".png");
            for (const auto& fam : animated_families) previews.push_back("_preview/strip-" + fam + ".png");
            reused_previews = true;
        }
    }
    if (build_ok && !reused_previews && (want_contact || options.preview)) {
        // --sheet for preview may be a family or sheet id; map sheet id -> families.
        std::string only_family;
        if (!options.preview_sheet.empty()) {
            bool matched_sheet = false;
            for (const auto& s : p.sheets) {
                if (s.id == options.preview_sheet) {
                    matched_sheet = true;
                    // Generate all families; filtered by include matching below.
                    break;
                }
            }
            if (matched_sheet) {
                // Build a synthetic family filter by limiting outcomes; handled after.
            } else {
                only_family = options.preview_sheet;
            }
        }
        std::vector<JobOutcome> preview_outcomes = outcomes;
        for (const auto& s : p.sheets) {
            if (s.id != options.preview_sheet) continue;
            preview_outcomes.erase(std::remove_if(preview_outcomes.begin(), preview_outcomes.end(),
                [&](const JobOutcome& o) {
                    if (!o.job) return true;
                    for (const auto& inc : s.include) {
                        if (glob_match(inc, o.job->id)) return false;
                    }
                    return true;
                }), preview_outcomes.end());
        }
        bool previews_ok = build_contact_sheets(env, preview_outcomes, only_family,
                                                options.preview_scale, options.preview_background,
                                                previews, diags);
        if (!previews_ok) build_ok = false;
        if (!build_animation_strips(env, preview_outcomes, options.preview_scale,
                                    options.preview_background, previews, diags)) {
            build_ok = false;
        }
    }
    previews_ms = elapsed_ms(previews_start);

    // ---- Final success & report ----
    int error_count = 0, warning_count = 0;
    for (const auto& d : diags) {
        if (d.severity == "error") ++error_count;
        else if (d.severity == "warning") ++warning_count;
    }
    const bool strict_fail = options.strict && warning_count > 0;
    const bool success = build_ok && error_count == 0 && !strict_fail;

    json report = json::object();
    report["schema"] = "pml.assets/1";
    report["project"] = p.name;
    report["pmlVersion"] = kVersion;
    report["success"] = success;
    report["stylePacks"] = p.style_names;
    {
        fs::path rel_out = fs::relative(out_root, p.root, ec);
        const std::string rel_s = rel_out.generic_string();
        if (!ec && rel_s.rfind("..", 0) != 0) report["out"] = rel_s;
        else report["out"] = out_root.string();
    }
    report["assets"] = assets_report;
    report["sheets"] = sheets_report;
    report["diagnostics"] = json::array();
    for (const auto& d : diags) report["diagnostics"].push_back(d.to_json());
    report["cache"] = json{{"enabled", !options.no_cache}, {"hits", hits}, {"misses", misses}};
    report["previews"] = previews;
    report["golden"] = golden_report;
    report["published"] = false;
    report["timing"] = json{{"durationMs", elapsed_ms(start_time)},
                            {"phases", json{{"jobs", jobs_ms},
                                            {"sheets", sheets_ms},
                                            {"previews", previews_ms}}}};

    result.previews = previews;
    result.success = success;
    result.exit_code = success ? 0 : 1;
    result.diagnostics = diags;
    result.validation = build_validation_json();

    if (success) {
        if (options.dry_run) {
            // Validate-only mode: nothing is published, staging is discarded.
            std::error_code ec2;
            fs::remove_all(staging, ec2);
            report["dryRun"] = true;
            result.published = false;
            result.report = std::move(report);
            return result;
        }
        // Merge ledger entries (preserve old entries for untouched assets).
        if (ledger["entries"].is_object()) {
            for (auto it = new_entries.begin(); it != new_entries.end(); ++it) {
                ledger["entries"][it.key()] = it.value();
            }
        } else {
            ledger["entries"] = new_entries;
        }
        ledger["schema"] = "pml.cache/1";
        report["published"] = true;
        write_text_file(staging / ".cache" / "ledger.json", ledger.dump(2) + "\n");
        write_text_file(staging / "assets.json", report.dump(2) + "\n");

        // Atomic publish: rename old -> backup, staging -> out, remove backup.
        const fs::path backup = out_root.parent_path() / (out_root.filename().string() + ".backup");
        fs::remove_all(backup, ec);
        bool had_old = fs::exists(out_root, ec);
        if (had_old) {
            fs::rename(out_root, backup, ec);
            if (ec) {
                add_diag(diags, "error", "project.io.write",
                         "cannot move previous output aside: " + ec.message());
                result.success = false;
                result.exit_code = 1;
                result.diagnostics = diags;
                report["success"] = false;
                report["published"] = false;
                report["diagnostics"] = json::array();
                for (const auto& d : diags) report["diagnostics"].push_back(d.to_json());
                result.report = std::move(report);
                fs::remove_all(staging, ec);
                return result;
            }
        }
        fs::rename(staging, out_root, ec);
        if (ec) {
            // Restore previous output.
            std::error_code ec2;
            if (had_old) fs::rename(backup, out_root, ec2);
            fs::remove_all(staging, ec2);
            add_diag(diags, "error", "project.io.write",
                     "cannot publish staged output: " + ec.message());
            result.success = false;
            result.exit_code = 1;
            result.diagnostics = diags;
            report["success"] = false;
            report["published"] = false;
            report["diagnostics"] = json::array();
            for (const auto& d : diags) report["diagnostics"].push_back(d.to_json());
            result.report = std::move(report);
            return result;
        }
        fs::remove_all(backup, ec);
        result.published = true;
    } else {
        // Failed build: discard staging, never corrupt the previous output tree.
        std::error_code ec2;
        fs::remove_all(staging, ec2);
    }

    result.report = std::move(report);
    return result;
}

} // namespace project_detail

} // namespace pml
