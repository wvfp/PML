#include "pml/project/baseline.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>

#include <nlohmann/json.hpp>

namespace pml {
namespace {

std::string now_iso() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ", tm.tm_year + 1900,
                  tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return buf;
}

} // namespace

bool baseline_load(const std::filesystem::path& out_root, Baseline& out, std::string& err) {
    err.clear();
    const std::filesystem::path path = out_root / ".baseline" / "manifest.json";
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return false;
    std::ifstream in(path);
    if (!in) {
        err = "cannot read baseline " + path.string();
        return false;
    }
    nlohmann::json j;
    try {
        in >> j;
    } catch (const std::exception& e) {
        err = "baseline " + path.string() + " is not valid JSON: " + e.what();
        return false;
    }
    if (!j.is_object() || !j.contains("entries") || !j["entries"].is_object()) {
        err = "baseline " + path.string() + " is missing the entries object";
        return false;
    }
    out.schema = j.value("schema", std::string("pml.baseline/1"));
    out.project = j.value("project", std::string());
    out.pml_version = j.value("pmlVersion", std::string());
    out.created_at = j.value("createdAt", std::string());
    out.entries.clear();
    for (auto it = j["entries"].begin(); it != j["entries"].end(); ++it) {
        if (!it.value().is_object()) continue;
        BaselineEntry e;
        e.asset = it.value().value("asset", std::string());
        e.sha256 = it.value().value("sha256", std::string());
        e.width = it.value().value("width", 0);
        e.height = it.value().value("height", 0);
        out.entries[it.key()] = std::move(e);
    }
    return true;
}

bool baseline_save(const std::filesystem::path& out_root, const Baseline& baseline,
                   std::string& err) {
    err.clear();
    const std::filesystem::path dir = out_root / ".baseline";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        err = "cannot create " + dir.string() + ": " + ec.message();
        return false;
    }
    nlohmann::json entries = nlohmann::json::object();
    for (const auto& [path, e] : baseline.entries) {
        entries[path] = nlohmann::json{{"asset", e.asset}, {"sha256", e.sha256},
                                       {"width", e.width}, {"height", e.height}};
    }
    nlohmann::json j{{"schema", "pml.baseline/1"},
                     {"project", baseline.project},
                     {"pmlVersion", baseline.pml_version},
                     {"createdAt", baseline.created_at.empty() ? now_iso() : baseline.created_at},
                     {"entries", entries}};
    std::ofstream out(dir / "manifest.json");
    if (!out) {
        err = "cannot write " + (dir / "manifest.json").string();
        return false;
    }
    out << j.dump(2) << "\n";
    return true;
}

BaselineDiff baseline_compare(const Baseline& baseline,
                              const std::map<std::string, BaselineEntry>& current) {
    BaselineDiff diff;
    for (const auto& [path, entry] : current) {
        auto it = baseline.entries.find(path);
        if (it == baseline.entries.end()) {
            diff.added.push_back(path);
            continue;
        }
        if (it->second.sha256 != entry.sha256) diff.changed.push_back(path);
        else ++diff.matched;
    }
    for (const auto& [path, entry] : baseline.entries) {
        if (!current.contains(path)) diff.missing.push_back(path);
    }
    return diff;
}

std::vector<ProjectDiagnostic> baseline_diagnostics(const Baseline& baseline,
                                                    const BaselineDiff& diff,
                                                    const std::string& file) {
    std::vector<ProjectDiagnostic> out;
    auto emit = [&](const char* code, const std::string& path, const std::string& asset,
                    const std::string& message, const std::string& hint) {
        ProjectDiagnostic d;
        d.severity = "warning";
        d.code = code;
        d.rule = code;
        d.message = message;
        d.hint = hint;
        d.asset_id = asset;
        d.file = file;
        (void)path;
        out.push_back(std::move(d));
    };
    for (const auto& path : diff.changed) {
        auto it = baseline.entries.find(path);
        const std::string asset = it != baseline.entries.end() ? it->second.asset : std::string();
        emit("golden.drift", path, asset,
             "output '" + path + "' no longer matches the golden baseline (" +
                 (it != baseline.entries.end() ? it->second.sha256.substr(0, 12) : std::string("?")) +
                 " -> the new render)",
             "If the change is intended run `pml project baseline` (or build with "
             "--golden update) to accept the new render; otherwise diff the template");
    }
    for (const auto& path : diff.added) {
        emit("golden.new", path, "",
             "output '" + path + "' has no golden baseline entry",
             "Add it to the baseline with `pml project baseline` once the render looks right");
    }
    for (const auto& path : diff.missing) {
        auto it = baseline.entries.find(path);
        emit("golden.stale", path, it != baseline.entries.end() ? it->second.asset : "",
             "baseline entry '" + path + "' was not produced by this build",
             "The asset was removed or its outputs moved; refresh the baseline to drop stale entries");
    }
    return out;
}

} // namespace pml