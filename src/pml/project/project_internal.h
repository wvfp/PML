#pragma once

// Internal shared data model for project loading / validation / building.

#include "project.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace pml::project_detail {

namespace fs = std::filesystem;
using nlohmann::json;

struct TemplateInfo {
    std::string name;
    std::string version;
    std::string title;
    std::string category;
    std::string description;
    std::string implementation_rel;
    std::string implementation_path; ///< absolute (empty if missing)
    std::string entry;
    std::string metadata_path;       ///< absolute metadata path
    std::vector<std::string> tags;
    json metadata;
    json defaults = json::object();
    json properties = json::object();
    json outputs = json::object();
    std::vector<std::string> required_params;
    bool additional_properties = false;
};

struct CollisionBox {
    std::optional<std::string> name;
    double x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] json to_json() const;
};

struct ResolvedJob {
    std::string id;
    std::string variant_id;
    std::string display_id;
    std::string family;
    std::string template_name;
    std::string source_rel;
    std::string source_abs;
    json params = json::object();
    std::string style_name;
    json style_overrides = json::object();
    bool has_size = false;
    int width = 0;
    int height = 0;
    bool has_pivot = false;
    bool pivot_explicit = false;
    double pivot_x = 0.5;
    double pivot_y = 0.5;
    bool seed_explicit = false;
    std::int64_t seed = 1;
    bool tags_explicit = false;
    std::vector<std::string> explicit_tags;
    bool collision_explicit = false;
    std::vector<CollisionBox> explicit_collision;
    std::string output_pattern;
    bool has_output_pattern = false;
    int asset_index = 0;
    int variant_index = 0;
    std::shared_ptr<const TemplateInfo> tmpl;
};

struct SheetSpec {
    std::string id;
    std::vector<std::string> include;
    std::string atlas;
    std::vector<std::string> meta;
    int cols = 0;
    int padding = 0;
    bool has_padding = false;
    double fps = 0.0;
    bool has_fps = false;
    json raw;
};

struct LoadedProject {
    fs::path manifest_path;
    fs::path root;
    fs::path out_dir;
    std::string name;
    json manifest;
    std::vector<std::string> style_abs_paths;
    std::vector<std::string> style_names;
    std::map<std::string, std::shared_ptr<const TemplateInfo>> templates;
    std::vector<ResolvedJob> jobs;
    std::vector<SheetSpec> sheets;
    std::vector<std::string> exports;
    std::string default_style;
    int default_padding = 0;
    // Resource quotas (manifest 'limits', 0 = unlimited).
    int limit_max_assets = 4096;
    std::int64_t limit_max_pixels = 268435456; ///< width*height*frames summed over jobs
    int limit_max_frames = 4096;
    bool has_contract_error = false; ///< true => CLI exit code 2
};

// ---- Diagnostics helpers ----
void add_diag(std::vector<ProjectDiagnostic>& diags, const std::string& severity,
              const std::string& code, const std::string& message,
              const std::string& hint = {}, const std::string& asset_id = {},
              const std::string& file = {}, int line = 0, int column = 0,
              const std::string& rule = {});
bool has_errors(const std::vector<ProjectDiagnostic>& diags);
bool has_contract_errors(const std::vector<ProjectDiagnostic>& diags);
std::string normalize_code(const std::string& message, const std::string& fallback);
int exit_code_for(const std::vector<ProjectDiagnostic>& diags, bool strict);

// ---- Generic helpers ----
std::string sha256_hex(const std::string& bytes);
std::string sha256_file(const fs::path& path, bool* ok = nullptr);
std::string canonical_json(const json& j);
bool read_text_file(const fs::path& path, std::string& out);
bool write_text_file(const fs::path& path, const std::string& content);
bool read_json_file(const fs::path& path, json& out, std::string& error);
bool glob_match(const std::string& pattern, const std::string& text);
std::string lower_ascii(std::string s);
std::string trim_ascii(const std::string& s);
bool parse_semver(const std::string& s);
bool is_valid_project_name(const std::string& s);
bool is_valid_pack_name(const std::string& s);
bool is_valid_template_name(const std::string& s);
bool is_valid_asset_id(const std::string& s);
bool is_valid_variant_id(const std::string& s);
bool is_valid_resource_id(const std::string& s);
bool is_safe_rel_path(const std::string& s);
bool is_safe_output_path(const std::string& s);
bool is_hex_color(const std::string& s);
bool is_unit_point(const json& v);
bool is_size_pair(const json& v);
std::string color_hex_or(const json& v, const std::string& fallback);
std::string join_style_pack_name(const std::vector<std::string>& names, const std::string& name);

// ---- Project loading ----
fs::path stdlib_assets_dir();
bool load_project(const std::string& manifest_arg, std::vector<ProjectDiagnostic>& diags,
                  LoadedProject& out);
std::string effective_out_root(const LoadedProject& p, const std::string& override_dir);
std::vector<const ResolvedJob*> filter_jobs(const LoadedProject& p, const std::string& filter);

// ---- Rendering / building (builder.cpp) ----
ProjectBuildResult build_project_impl(const ProjectBuildOptions& options);

} // namespace pml::project_detail