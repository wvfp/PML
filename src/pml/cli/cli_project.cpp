// ==========================================================================================================================================================================================================================================═
// PML CLI — `pml project` subcommands (M2)
//
//   pml project build    [MANIFEST] [--filter GLOB] [--out DIR] [--no-cache] [--strict] [--preview]
//                        [--golden off|check|update]
//   pml project validate [MANIFEST] [--filter GLOB] [--strict] [--rendered]
//   pml project baseline [MANIFEST] [--filter GLOB]
//   pml project describe [MANIFEST] [--filter GLOB]
//   pml project preview  [MANIFEST] [--sheet NAME|FAMILY] [--filter GLOB] [--scale N] [--background MODE]
//   pml project inspect  ASSET_ID [MANIFEST]
//   pml project init     [DIR] [--style NAME] [--families LIST]
//
// All subcommands accept --json for machine-readable output.
// ==========================================================================================================================================================================================================================================═

#include "cli_project.h"

#include "pml/project/project.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace pml {
namespace {

const char* kProjectUsage =
    "Usage: pml project <command> [options]\n"
    "\n"
    "Commands:\n"
    "  build    [MANIFEST] [--filter GLOB] [--out DIR] [--no-cache] [--strict] [--preview]\n"
    "           [--golden off|check|update]\n"
    "  validate [MANIFEST] [--filter GLOB] [--strict] [--rendered]\n"
    "  baseline [MANIFEST] [--filter GLOB]\n"
    "  describe [MANIFEST] [--filter GLOB]\n"
    "  preview  [MANIFEST] [--sheet NAME|FAMILY] [--filter GLOB] [--scale N] [--background MODE]\n"
    "  inspect  ASSET_ID [MANIFEST]\n"
    "  init     [DIR] [--style NAME] [--families LIST]\n"
    "\n"
    "Common options:\n"
    "  --manifest PATH     Project manifest (default: pml.project.json)\n"
    "  --golden MODE       off | check | update the golden baseline (build, baseline)\n"
    "  --rendered          Render into staging and run quality rules (validate)\n"
    "  --json              Emit machine-readable JSON on stdout\n"
    "  -h, --help          Show this help\n";

void print_diagnostics(const std::vector<ProjectDiagnostic>& diags)
{
    for (const auto& d : diags) {
        std::ostream& os = (d.severity == "error") ? std::cerr : std::cout;
        os << "  ";
        if (!d.file.empty()) {
            os << d.file;
            if (d.line > 0) os << ":" << d.line;
            if (d.column > 0) os << ":" << d.column;
            os << ": ";
        }
        os << d.severity << " [" << d.code << "] " << d.message;
        if (!d.asset_id.empty()) os << " (" << d.asset_id << ")";
        os << "\n";
        if (!d.hint.empty()) os << "    hint: " << d.hint << "\n";
    }
}

bool is_contract_code(const std::string& code)
{
    return code.rfind("project.manifest", 0) == 0 || code.rfind("project.schema", 0) == 0
           || code.rfind("project.io", 0) == 0 || code.rfind("project.path", 0) == 0;
}

int exit_code_for_diags(bool ok, const std::vector<ProjectDiagnostic>& diags, bool strict)
{
    bool has_error = false;
    bool has_contract = false;
    int warnings = 0;
    for (const auto& d : diags) {
        if (d.severity == "error") {
            has_error = true;
            if (is_contract_code(d.code)) has_contract = true;
        } else if (d.severity == "warning") {
            ++warnings;
        }
    }
    if (has_contract) return 2;
    if (has_error) return 1;
    if (strict && warnings > 0) return 1;
    return ok ? 0 : 1;
}

void print_json(const nlohmann::json& j)
{
    std::cout << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << "\n";
}

int print_validation(const nlohmann::json& out, const std::vector<ProjectDiagnostic>& diags,
                     bool strict)
{
    bool ok = out.value("success", false);
    int errors = out.value("errors", 0);
    int warnings = out.value("warnings", 0);
    std::cout << "Project " << out.value("project", std::string("(unknown)"))
              << ": " << (ok ? "valid" : "invalid")
              << " (" << errors << " error(s), " << warnings << " warning(s))\n";
    print_diagnostics(diags);
    return exit_code_for_diags(ok, diags, strict);
}

int cmd_build(const std::vector<std::string>& pos, const ProjectBuildOptions& opts, bool json_mode,
              bool preview_mode)
{
    ProjectBuildOptions o = opts;
    o.preview = preview_mode ? true : opts.preview;
    if (!pos.empty()) o.manifest = pos[0];
    if (preview_mode && o.filter.empty() && !o.preview_sheet.empty()) o.filter = "";

    ProjectBuildResult res = project_build(o);
    if (json_mode) {
        print_json(res.report);
    } else {
        const auto& assets = res.report.value("assets", nlohmann::json::array());
        for (const auto& a : assets) {
            std::string id = a.value("id", "?");
            std::string status = a.value("status", "?");
            std::cout << "[" << status << "] " << id;
            if (a.contains("outputs") && a["outputs"].is_array() && !a["outputs"].empty()) {
                std::cout << " ->";
                for (const auto& out : a["outputs"]) {
                    if (out.contains("path")) std::cout << " " << out["path"].get<std::string>();
                }
            }
            std::cout << "\n";
        }
        print_diagnostics(res.diagnostics);
        if (res.success) {
            int hits = res.report["cache"].value("hits", 0);
            int misses = res.report["cache"].value("misses", 0);
            int ms = res.report.value("timing", nlohmann::json::object()).value("durationMs", 0);
            std::cout << (res.published ? "Published" : "Built") << " " << assets.size()
                      << " asset(s) to " << res.out_dir << " (cache: " << hits << " hit / "
                      << misses << " miss, " << ms << " ms)\n";
            if (res.report.contains("previews")) {
                for (const auto& p : res.report["previews"]) {
                    std::cout << "  preview: " << p.get<std::string>() << "\n";
                }
            }
        } else {
            std::cerr << "Build failed; no outputs were published.\n";
        }
    }
    return res.exit_code;
}

int cmd_validate(const std::vector<std::string>& pos, const ProjectBuildOptions& opts,
                 bool json_mode, bool rendered)
{
    std::string manifest = pos.empty() ? "pml.project.json" : pos[0];
    if (rendered) {
        // Render into staging, run the quality rules, discard the outputs.
        ProjectBuildOptions o = opts;
        o.preview = false;
        o.dry_run = true;
        o.rules = true;
        // Pixel rules need fresh renders: cached entries carry no pixels.
        o.no_cache = true;
        ProjectBuildResult res = project_build(o);
        if (json_mode) {
            print_json(res.report);
        } else {
            const auto& assets = res.report.value("assets", nlohmann::json::array());
            std::cout << "Rendered validation of " << assets.size() << " asset(s): "
                      << (res.success ? "ok" : "failed") << "\n";
            print_diagnostics(res.diagnostics);
            if (res.report.contains("golden") && res.report["golden"].is_object()) {
                const auto& g = res.report["golden"];
                std::cout << "  golden: mode=" << g.value("mode", std::string("off"));
                if (g.contains("changed")) {
                    std::cout << " matched=" << g.value("matched", 0)
                              << " changed=" << g.value("changed", 0)
                              << " added=" << g.value("added", 0)
                              << " missing=" << g.value("missing", 0);
                }
                std::cout << "\n";
            }
        }
        return res.exit_code;
    }
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    bool ok = project_validate(manifest, opts.filter, opts.strict, out, diags);
    if (json_mode) {
        print_json(out);
        return exit_code_for_diags(ok, diags, opts.strict);
    }
    return print_validation(out, diags, opts.strict);
}

int cmd_baseline(const std::vector<std::string>& pos, const ProjectBuildOptions& opts,
                 bool json_mode)
{
    ProjectBuildOptions o = opts;
    o.preview = false;
    o.dry_run = false;
    o.golden = "update";
    if (!pos.empty()) o.manifest = pos[0];
    ProjectBuildResult res = project_build(o);
    if (json_mode) {
        print_json(res.report);
        return res.exit_code;
    }
    const auto& g = res.report.value("golden", nlohmann::json::object());
    if (res.success && g.value("updated", false)) {
        std::cout << "Golden baseline updated: " << g.value("entries", 0) << " output(s) in "
                  << res.out_dir << "/.baseline/manifest.json\n";
    } else {
        std::cerr << "Baseline not updated; the build did not succeed.\n";
        print_diagnostics(res.diagnostics);
    }
    return res.exit_code;
}

int cmd_describe(const std::vector<std::string>& pos, const ProjectBuildOptions& opts,
                 bool json_mode)
{
    std::string manifest = pos.empty() ? "pml.project.json" : pos[0];
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    bool ok = project_describe(manifest, opts.filter, out, diags);
    if (json_mode) {
        print_json(out);
    } else {
        std::cout << "Project " << out.value("project", std::string("(unknown)")) << "\n";
        std::cout << "  out: " << out.value("out", std::string("")) << "\n";
        if (out.contains("stylePacks") && out["stylePacks"].is_array()) {
            std::cout << "  styles:";
            for (const auto& s : out["stylePacks"]) std::cout << " " << s.dump();
            std::cout << "\n";
        }
        const auto& assets = out.value("assets", nlohmann::json::array());
        std::cout << "  assets (" << assets.size() << "):\n";
        for (const auto& a : assets) {
            std::cout << "    " << a.value("id", "?");
            if (a.contains("template")) std::cout << " template=" << a["template"].get<std::string>();
            if (a.contains("source")) std::cout << " source=" << a["source"].get<std::string>();
            if (a.contains("family")) std::cout << " family=" << a["family"].get<std::string>();
            if (a.contains("variant")) std::cout << " variant=" << a["variant"].get<std::string>();
            std::cout << "\n";
        }
        print_diagnostics(diags);
    }
    return exit_code_for_diags(ok, diags, false);
}

int cmd_inspect(const std::vector<std::string>& pos, const ProjectBuildOptions& opts,
                bool json_mode)
{
    if (pos.empty()) {
        std::cerr << "Error: inspect requires an ASSET_ID argument.\n";
        return 2;
    }
    std::string asset_id = pos[0];
    std::string manifest = pos.size() > 1 ? pos[1] : "pml.project.json";
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    bool ok = project_inspect(manifest, asset_id, out, diags);
    if (json_mode) {
        print_json(out);
    } else {
        std::cout << "Asset " << asset_id << " (project "
                  << out.value("project", std::string("(unknown)")) << ")\n";
        if (out.contains("asset") && out["asset"].is_object()) {
            const auto& a = out["asset"];
            if (a.contains("template")) std::cout << "  template: " << a["template"] << "\n";
            if (a.contains("source")) std::cout << "  source: " << a["source"] << "\n";
            if (a.contains("family")) std::cout << "  family: " << a["family"] << "\n";
        }
        if (out.contains("variants") && out["variants"].is_array()) {
            std::cout << "  variants (" << out["variants"].size() << "):\n";
            for (const auto& v : out["variants"]) {
                std::cout << "    " << v.value("id", "?");
                if (v.contains("variant")) std::cout << " (variant " << v["variant"] << ")";
                std::cout << "\n";
            }
        }
        if (out.contains("lastBuild") && out["lastBuild"].is_object() && !out["lastBuild"].empty()) {
            std::cout << "  last build: " << out["lastBuild"].value("status", "unknown") << "\n";
        } else {
            std::cout << "  last build: (not built)\n";
        }
        print_diagnostics(diags);
    }
    return exit_code_for_diags(ok, diags, false);
}

int cmd_init(const std::vector<std::string>& pos, const std::string& style,
             const std::string& families, bool json_mode)
{
    std::string dir = pos.empty() ? "." : pos[0];
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    bool ok = project_init(dir, style, families, out, diags);
    if (json_mode) {
        print_json(out);
    } else {
        if (ok) {
            std::cout << "Initialized project in " << out.value("dir", dir) << "\n";
            if (out.contains("files")) {
                for (const auto& f : out["files"]) {
                    if (f.is_string()) std::cout << "  created " << f.get<std::string>() << "\n";
                }
            }
        } else {
            std::cerr << "Project init failed.\n";
        }
        print_diagnostics(diags);
    }
    return exit_code_for_diags(ok, diags, false);
}

} // namespace

int run_project_cli(int argc, char* argv[])
{
    if (argc < 3) {
        std::cout << kProjectUsage;
        return 0;
    }
    std::string sub = argv[2];
    if (sub == "-h" || sub == "--help" || sub == "help") {
        std::cout << kProjectUsage;
        return 0;
    }

    ProjectBuildOptions opts;
    bool json_mode = false;
    bool rendered = false;
    std::string style = "forest-cel";
    std::string families = "icon,tile";
    std::vector<std::string> pos;

    auto need_value = [&](int& i, const char* flag) -> std::string {
        if (i + 1 >= argc) {
            std::cerr << "Error: " << flag << " requires a value.\n";
            return {};
        }
        return argv[++i];
    };

    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--json") {
            json_mode = true;
        } else if (a == "--strict") {
            opts.strict = true;
        } else if (a == "--preview") {
            opts.preview = true;
        } else if (a == "--no-cache") {
            opts.no_cache = true;
        } else if (a == "--rendered") {
            rendered = true;
        } else if (a == "--golden") {
            std::string v = need_value(i, "--golden");
            if (v != "off" && v != "check" && v != "update") {
                std::cerr << "Error: --golden expects off|check|update.\n";
                return 2;
            }
            opts.golden = v;
        } else if (a == "--filter" || a == "--out" || a == "--jobs" || a == "--sheet"
                   || a == "--scale" || a == "--background" || a == "--manifest"
                   || a == "--style" || a == "--families") {
            std::string v = need_value(i, a.c_str());
            if (a == "--filter") opts.filter = v;
            else if (a == "--out") opts.out_dir = v;
            else if (a == "--jobs") opts.jobs = std::max(1, std::atoi(v.c_str()));
            else if (a == "--sheet") opts.preview_sheet = v;
            else if (a == "--scale") opts.preview_scale = std::max(1, std::atoi(v.c_str()));
            else if (a == "--background") opts.preview_background = v;
            else if (a == "--manifest") opts.manifest = v;
            else if (a == "--style") style = v;
            else if (a == "--families") families = v;
        } else if (a == "-h" || a == "--help") {
            std::cout << kProjectUsage;
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "Error: unknown option for 'pml project " << sub << "': " << a << "\n";
            return 2;
        } else {
            pos.push_back(a);
        }
    }
    if (opts.manifest != "pml.project.json" && sub != "init" && sub != "inspect") {
        pos.insert(pos.begin(), opts.manifest);
    }

    if (sub == "build") return cmd_build(pos, opts, json_mode, false);
    if (sub == "preview") return cmd_build(pos, opts, json_mode, true);
    if (sub == "validate") return cmd_validate(pos, opts, json_mode, rendered);
    if (sub == "baseline") return cmd_baseline(pos, opts, json_mode);
    if (sub == "describe") return cmd_describe(pos, opts, json_mode);
    if (sub == "inspect") return cmd_inspect(pos, opts, json_mode);
    if (sub == "init") return cmd_init(pos, style, families, json_mode);

    std::cerr << "Error: unknown project subcommand: " << sub << "\n" << kProjectUsage;
    return 2;
}

} // namespace pml