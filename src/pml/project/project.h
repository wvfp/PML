#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Project Model & Build Pipeline (M2)
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Implements the pml.project/1 manifest, pml.template/1 metadata, validation,
// deterministic content-addressed build, cache, atlas/Aseprite sheets, contact
// sheets and build report defined in docs/PROJECT_FORMAT.md.
// ==========================================================================================================================================================================================================================================═

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace pml {

struct ProjectDiagnostic {
    std::string severity = "error";   ///< error | warning | info
    std::string code;
    std::string rule;
    std::string message;
    std::string hint;
    std::string asset_id;
    std::string file;
    int line = 0;
    int column = 0;

    [[nodiscard]] nlohmann::json to_json() const;
};

struct ProjectBuildOptions {
    std::string manifest = "pml.project.json";
    std::string filter;                     ///< Glob on asset id (restricts expansion after validation)
    bool preview = false;                   ///< Generate contact sheets
    bool no_cache = false;                  ///< Force rebuild even when cache entry exists
    bool strict = false;                    ///< Treat warnings as errors
    int jobs = 1;                           ///< Worker threads for the build (1 = in-process serial)
    std::string out_dir;                    ///< Optional --out override (relative to project root)
    int preview_scale = 1;                  ///< 1 | 2 | 4
    std::string preview_background = "checker"; ///< checker | theme | white | black
    std::string preview_sheet;              ///< Optional --sheet: family or sheet id
    bool rules = true;                      ///< Run the M4 quality rule engine on rendered frames
    std::string golden = "check";           ///< off | check | update (golden baseline)
    bool dry_run = false;                   ///< Render and validate without publishing outputs
};

struct ProjectBuildResult {
    bool success = false;
    bool published = false;
    int exit_code = 0;                      ///< 0 ok, 1 validation/runtime errors, 2 usage/IO/contract errors
    std::string out_dir;
    nlohmann::json report;
    nlohmann::json validation;
    std::vector<ProjectDiagnostic> diagnostics;
    std::vector<std::string> previews;
};

/// Static validation and expansion without rendering. `filter` is an optional
/// asset-id glob. `out` receives a pml.validate/1 JSON summary.
[[nodiscard]] bool project_validate(const std::string& manifest,
                                    const std::string& filter,
                                    bool strict,
                                    nlohmann::json& out,
                                    std::vector<ProjectDiagnostic>& diagnostics);

/// Describe the resolved build plan without rendering (pml.describe/1).
[[nodiscard]] bool project_describe(const std::string& manifest,
                                    const std::string& filter,
                                    nlohmann::json& out,
                                    std::vector<ProjectDiagnostic>& diagnostics);

/// Build all (or filtered) assets, publish outputs + assets.json atomically,
/// and return the report inside the result.
[[nodiscard]] ProjectBuildResult project_build(const ProjectBuildOptions& options);

/// Inspect one asset from the manifest plus its resolved variants and last
/// build entry (if <out>/assets.json exists).
[[nodiscard]] bool project_inspect(const std::string& manifest,
                                   const std::string& asset_id,
                                   nlohmann::json& out,
                                   std::vector<ProjectDiagnostic>& diagnostics);

/// List the style packs a project resolves (pml.styles/1). Summary only:
/// name, description, version, base, extends, locked groups, token groups.
[[nodiscard]] bool project_list_styles(const std::string& manifest,
                                       nlohmann::json& out,
                                       std::vector<ProjectDiagnostic>& diagnostics);

/// Describe one resolved style pack (pml.style.describe/1): full token tree,
/// constraints, palette roles/ramps and the flattened token path list.
[[nodiscard]] bool project_describe_style(const std::string& manifest,
                                          const std::string& name,
                                          nlohmann::json& out,
                                          std::vector<ProjectDiagnostic>& diagnostics);

/// List templates available to a project (built-ins + manifest overrides),
/// optionally filtered by category (pml.templates/1).
[[nodiscard]] bool project_list_templates(const std::string& manifest,
                                          const std::string& category,
                                          nlohmann::json& out,
                                          std::vector<ProjectDiagnostic>& diagnostics);

/// Describe one template by name: metadata, params schema, defaults, outputs
/// and implementation paths (pml.template.describe/1).
[[nodiscard]] bool project_describe_template(const std::string& manifest,
                                             const std::string& name,
                                             nlohmann::json& out,
                                             std::vector<ProjectDiagnostic>& diagnostics);

/// Scaffold a project directory: pml.project.json + style pack + example assets.
[[nodiscard]] bool project_init(const std::string& dir,
                                const std::string& style,
                                const std::string& families,
                                nlohmann::json& out,
                                std::vector<ProjectDiagnostic>& diagnostics);

} // namespace pml