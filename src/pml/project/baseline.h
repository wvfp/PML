#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Project Golden Baseline — M4
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// A baseline is a small manifest of expected output hashes stored inside the
// project output tree:
//
//   <out>/.baseline/manifest.json      schema "pml.baseline/1"
//
// `pml project build --golden update` writes it, `--golden check` (default when
// the file exists) compares each rendered output against it and reports
// `golden.drift` / `golden.new` / `golden.stale` warnings. Because the file
// lives in `<out>`, a fresh clone has no baseline and checks stay quiet until
// one is created explicitly.
// ==========================================================================================================================================================================================================================================═

#include "pml/project/project.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pml {

struct BaselineEntry {
    std::string asset;   ///< display id that produced the output
    std::string sha256;
    int width = 0;
    int height = 0;
};

struct Baseline {
    std::string schema = "pml.baseline/1";
    std::string project;
    std::string pml_version;
    std::string created_at;
    std::map<std::string, BaselineEntry> entries; ///< output path (posix) -> entry
};

/// Load `<out_root>/.baseline/manifest.json`. Returns false with an empty `err`
/// when the file simply does not exist (no baseline yet).
[[nodiscard]] bool baseline_load(const std::filesystem::path& out_root, Baseline& out,
                                 std::string& err);

/// Write the baseline into `<out_root>/.baseline/manifest.json` (creating dirs).
[[nodiscard]] bool baseline_save(const std::filesystem::path& out_root, const Baseline& baseline,
                                 std::string& err);

struct BaselineDiff {
    int matched = 0;
    std::vector<std::string> changed; ///< hash differs from the baseline
    std::vector<std::string> added;   ///< rendered now, absent from the baseline
    std::vector<std::string> missing; ///< in the baseline, not rendered now
};

[[nodiscard]] BaselineDiff baseline_compare(const Baseline& baseline,
                                            const std::map<std::string, BaselineEntry>& current);

/// One warning per changed/added/missing output. `file` is attached to each
/// diagnostic (usually the project manifest path).
[[nodiscard]] std::vector<ProjectDiagnostic> baseline_diagnostics(
    const Baseline& baseline, const BaselineDiff& diff, const std::string& file);

} // namespace pml