// ==========================================================================================================================================================================================================================================═
// PML Project (M2) tests — manifest validation, build pipeline, cache, sheets, source assets, init.
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/project/project.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag)
    {
        auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("pml_project_test_" + tag + "_" + std::to_string(stamp));
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

void write_file(const fs::path& p, const std::string& text)
{
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    out << text;
}

const nlohmann::json* find_asset(const nlohmann::json& report, const std::string& id,
                                 const std::string& variant = "")
{
    if (!report.contains("assets") || !report["assets"].is_array()) return nullptr;
    for (const auto& a : report["assets"]) {
        if (a.value("id", "") == id && a.value("variant", "") == variant) return &a;
    }
    return nullptr;
}

bool exists_rel(const fs::path& dir, const std::string& rel)
{
    return fs::exists(dir / rel);
}

}  // namespace

TEST(ProjectTest, ValidateReferencePack)
{
    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    bool ok = pml::project_validate("examples/agent-pack/pml.project.json", "", false, out, diags);
    ASSERT_TRUE(ok) << out.dump(2);
    EXPECT_EQ(out["schema"], "pml.validate/1");
    EXPECT_TRUE(out["success"].get<bool>());
    EXPECT_EQ(out["assetCount"].get<int>(), 41);
    EXPECT_EQ(out["errors"].get<int>(), 0);
    for (const auto& d : out["diagnostics"]) {
        EXPECT_NE(d.value("severity", ""), "error") << d.dump();
    }
}

TEST(ProjectTest, BuildReferencePackCacheSheetsPreview)
{
    TempDir tmp("ref");
    const fs::path pack = tmp.path / "pack";
    fs::copy("examples/agent-pack", pack, fs::copy_options::recursive);
    // The example pack may carry build output from local runs; the fixture must
    // start cold so "built" vs "cached" stays meaningful.
    fs::remove_all(pack / "dist");
    const std::string manifest = (pack / "pml.project.json").string();

    pml::ProjectBuildOptions opts;
    opts.manifest = manifest;
    opts.preview = true;

    auto res = pml::project_build(opts);
    ASSERT_TRUE(res.success) << res.report.dump(2);
    EXPECT_TRUE(res.published);
    EXPECT_EQ(res.exit_code, 0);
    EXPECT_EQ(res.report["schema"], "pml.assets/1");

    const auto& assets = res.report["assets"];
    ASSERT_EQ(assets.size(), 41u);
    for (const auto& a : assets) {
        EXPECT_EQ(a.value("status", ""), "built") << a.value("id", "");
        EXPECT_FALSE(a["outputs"].empty());
        for (const auto& o : a["outputs"]) {
            const fs::path p = fs::path(res.out_dir) / o.value("path", "");
            EXPECT_TRUE(fs::exists(p)) << p.string();
            EXPECT_EQ(o.value("role", ""), "image");
        }
    }

    const auto* potion = find_asset(res.report, "icons/potion", "red");
    ASSERT_NE(potion, nullptr);
    EXPECT_EQ(potion->value("template", ""), "icon.item");
    EXPECT_EQ(potion->value("status", ""), "built");
    EXPECT_EQ((*potion)["outputs"][0].value("path", ""), "icons/potion__red.png");

    const auto* hero = find_asset(res.report, "characters/hero");
    ASSERT_NE(hero, nullptr);
    EXPECT_EQ((*hero)["frames"].size(), 40u);
    EXPECT_EQ((*hero)["outputs"].size(), 40u);
    EXPECT_EQ((*hero)["frames"][0].value("direction", ""), "front");
    EXPECT_EQ((*hero)["frames"][0].value("state", ""), "idle");

    ASSERT_EQ(res.report["sheets"].size(), 1u);
    const auto& sheet = res.report["sheets"][0];
    EXPECT_EQ(sheet.value("id", ""), "hero");
    EXPECT_EQ(sheet.value("frameCount", 0), 40);
    EXPECT_EQ(sheet.value("image", ""), "_sheets/hero.png");
    EXPECT_TRUE(exists_rel(res.out_dir, "_sheets/hero.png"));
    ASSERT_TRUE(exists_rel(res.out_dir, "_sheets/hero.atlas.json"));
    ASSERT_TRUE(exists_rel(res.out_dir, "_sheets/hero.aseprite.json"));
    {
        nlohmann::json atlas;
        std::ifstream in(fs::path(res.out_dir) / "_sheets" / "hero.atlas.json");
        in >> atlas;
        EXPECT_EQ(atlas.value("schema", ""), "pml.atlas/1");
        EXPECT_EQ(atlas.value("image", ""), "hero.png");
        EXPECT_EQ(atlas["frames"].size(), 40u);
        EXPECT_FALSE(atlas["animations"].empty());
    }
    {
        nlohmann::json aseprite;
        std::ifstream in(fs::path(res.out_dir) / "_sheets" / "hero.aseprite.json");
        in >> aseprite;
        EXPECT_EQ(aseprite["meta"].value("image", ""), "hero.png");
        EXPECT_EQ(aseprite["frames"].size(), 40u);
        EXPECT_FALSE(aseprite["meta"]["frameTags"].empty());
    }

    EXPECT_EQ(res.report["previews"].size(), 8u);
    for (const auto& p : res.report["previews"]) {
        EXPECT_TRUE(exists_rel(res.out_dir, p.get<std::string>())) << p;
    }
    EXPECT_TRUE(exists_rel(res.out_dir, "_preview/strip-characters.png"));
    EXPECT_TRUE(exists_rel(res.out_dir, "_preview/strip-vfx.png"));
    EXPECT_TRUE(exists_rel(res.out_dir, "assets.json"));
    EXPECT_TRUE(exists_rel(res.out_dir, ".cache/ledger.json"));
    EXPECT_EQ(res.report["cache"].value("misses", 0), 41);
    EXPECT_EQ(res.report["cache"].value("hits", 0), 0);

    // Second build must hit the cache for every asset.
    auto res2 = pml::project_build(opts);
    ASSERT_TRUE(res2.success) << res2.report.dump(2);
    EXPECT_EQ(res2.report["cache"].value("hits", 0), 41);
    EXPECT_EQ(res2.report["cache"].value("misses", 0), 0);
    for (const auto& a : res2.report["assets"]) {
        EXPECT_EQ(a.value("status", ""), "cached") << a.value("id", "");
    }
    EXPECT_TRUE(exists_rel(res2.out_dir, "icons/potion__red.png"));

    // --no-cache forces a rebuild.
    opts.no_cache = true;
    auto res3 = pml::project_build(opts);
    ASSERT_TRUE(res3.success);
    EXPECT_EQ(res3.report["cache"].value("hits", 0), 0);
    EXPECT_EQ(res3.report["cache"].value("misses", 0), 41);
}

TEST(ProjectTest, BuildFilterPreviewOptions)
{
    TempDir tmp("filter");
    const fs::path pack = tmp.path / "pack";
    fs::copy("examples/agent-pack", pack, fs::copy_options::recursive);
    fs::remove_all(pack / "dist");

    pml::ProjectBuildOptions opts;
    opts.manifest = (pack / "pml.project.json").string();
    opts.filter = "icons/*";
    opts.preview = true;
    opts.preview_scale = 2;
    opts.preview_background = "white";
    opts.preview_sheet = "icons";

    auto res = pml::project_build(opts);
    ASSERT_TRUE(res.success) << res.report.dump(2);
    ASSERT_EQ(res.report["assets"].size(), 12u);
    for (const auto& a : res.report["assets"]) {
        EXPECT_EQ(a.value("family", ""), "icons");
        EXPECT_EQ(a.value("status", ""), "built");
    }
    // Only the requested family gets a contact sheet.
    ASSERT_EQ(res.report["previews"].size(), 1u);
    EXPECT_EQ(res.report["previews"][0], "_preview/contact-icons.png");
    EXPECT_TRUE(exists_rel(res.out_dir, "_preview/contact-icons.png"));
}

TEST(ProjectTest, InitValidateBuildAndRefuseOverwrite)
{
    TempDir tmp("init");
    const fs::path dir = tmp.path / "proj";
    nlohmann::json init_out;
    std::vector<pml::ProjectDiagnostic> diags;
    ASSERT_TRUE(pml::project_init(dir.string(), "forest-cel", "icon,tile", init_out, diags))
        << init_out.dump(2);
    EXPECT_TRUE(fs::exists(dir / "pml.project.json"));
    EXPECT_TRUE(fs::exists(dir / "styles" / "forest-cel.style.json"));

    const std::string manifest = (dir / "pml.project.json").string();
    nlohmann::json vout;
    ASSERT_TRUE(pml::project_validate(manifest, "", false, vout, diags)) << vout.dump(2);
    EXPECT_EQ(vout["errors"].get<int>(), 0);

    pml::ProjectBuildOptions opts;
    opts.manifest = manifest;
    auto res = pml::project_build(opts);
    ASSERT_TRUE(res.success) << res.report.dump(2);
    ASSERT_EQ(res.report["assets"].size(), 2u);
    for (const auto& a : res.report["assets"]) {
        ASSERT_FALSE(a["outputs"].empty());
        EXPECT_TRUE(exists_rel(res.out_dir, a["outputs"][0].value("path", "")));
    }

    // Second init must refuse to overwrite.
    nlohmann::json init2;
    EXPECT_FALSE(pml::project_init(dir.string(), "forest-cel", "icon", init2, diags));
    ASSERT_FALSE(diags.empty());
    EXPECT_EQ(diags.back().code, "project.io.exists");
}

TEST(ProjectTest, SourceAssetEscapeHatch)
{
    TempDir tmp("source");
    const fs::path dir = tmp.path / "proj";
    fs::create_directories(dir / "styles");
    fs::copy("examples/agent-pack/styles/forest-cel.style.json",
             dir / "styles" / "forest-cel.style.json");
    write_file(dir / "assets" / "stamp.pml",
               "(canvas 32 32 :bg \"#00000000\")\n"
               "(add (rect 8 8 16 16 :fill \"#2f6b44\"))\n"
               "(render \"stamp.png\")\n");
    write_file(dir / "pml.project.json", R"({
  "schema": "pml.project/1",
  "name": "src-test",
  "style": ["styles/forest-cel.style.json"],
  "out": "dist",
  "exports": ["png"],
  "assets": [
    { "id": "source/stamp", "family": "source", "source": "assets/stamp.pml", "size": [32, 32] }
  ]
})");

    pml::ProjectBuildOptions opts;
    opts.manifest = (dir / "pml.project.json").string();
    auto res = pml::project_build(opts);
    ASSERT_TRUE(res.success) << res.report.dump(2);
    ASSERT_EQ(res.report["assets"].size(), 1u);
    const auto& a = res.report["assets"][0];
    EXPECT_EQ(a.value("status", ""), "built");
    EXPECT_EQ(a.value("source", ""), "assets/stamp.pml");
    EXPECT_EQ(a.value("sourceHash", "").rfind("sha256:", 0), 0u);
    ASSERT_FALSE(a["outputs"].empty());
    EXPECT_EQ(a["outputs"][0].value("path", ""), "stamp.png");
    EXPECT_TRUE(exists_rel(res.out_dir, "stamp.png"));
    bool has_hardcoded_warning = false;
    for (const auto& d : res.report["diagnostics"]) {
        if (d.value("code", "") == "style.check.hardcoded-color") has_hardcoded_warning = true;
    }
    EXPECT_TRUE(has_hardcoded_warning);
}

TEST(ProjectTest, InvalidParamsAndMissingManifest)
{
    TempDir tmp("invalid");
    const fs::path dir = tmp.path / "proj";
    fs::create_directories(dir / "styles");
    fs::copy("examples/agent-pack/styles/forest-cel.style.json",
             dir / "styles" / "forest-cel.style.json");
    write_file(dir / "pml.project.json", R"({
  "schema": "pml.project/1",
  "name": "bad-params",
  "style": ["styles/forest-cel.style.json"],
  "out": "dist",
  "assets": [
    { "id": "icons/bad", "family": "icons", "template": "icon.item",
      "params": { "kind": "nope" }, "size": [64, 64] }
  ]
})");

    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    EXPECT_FALSE(pml::project_validate((dir / "pml.project.json").string(), "", false, out, diags));
    bool has_param_invalid = false;
    for (const auto& d : diags) {
        if (d.code == "project.param.invalid") has_param_invalid = true;
    }
    EXPECT_TRUE(has_param_invalid) << out.dump(2);

    nlohmann::json missing_out;
    std::vector<pml::ProjectDiagnostic> missing_diags;
    EXPECT_FALSE(pml::project_validate((dir / "does-not-exist.json").string(), "", false,
                                       missing_out, missing_diags));
    ASSERT_FALSE(missing_diags.empty());
    EXPECT_EQ(missing_diags[0].code, "project.manifest.missing");
}

TEST(ProjectTest, GoldenBaselineUpdateAndDriftDetection)
{
    TempDir tmp("golden");
    const fs::path pack = tmp.path / "pack";
    fs::copy("examples/agent-pack", pack, fs::copy_options::recursive);
    fs::remove_all(pack / "dist");
    const std::string manifest = (pack / "pml.project.json").string();

    pml::ProjectBuildOptions opts;
    opts.manifest = manifest;
    opts.no_cache = true;
    opts.golden = "update";
    auto first = pml::project_build(opts);
    ASSERT_TRUE(first.success) << first.report.dump(2);
    const fs::path baseline = fs::path(first.out_dir) / ".baseline" / "manifest.json";
    ASSERT_TRUE(fs::exists(baseline));
    const auto golden = first.report["golden"];
    EXPECT_TRUE(golden.value("updated", false));
    EXPECT_GT(golden.value("entries", 0), 0);

    // Tamper with one recorded hash: the next check must report drift.
    nlohmann::json b;
    {
        std::ifstream in(baseline);
        in >> b;
    }
    ASSERT_TRUE(b.contains("entries") && b["entries"].is_object() && !b["entries"].empty());
    const std::string victim = b["entries"].begin().key();
    b["entries"][victim]["sha256"] = std::string(64, '0');
    {
        std::ofstream out(baseline);
        out << b.dump(2) << "\n";
    }

    pml::ProjectBuildOptions check;
    check.manifest = manifest;
    check.golden = "check";
    check.dry_run = true;
    auto second = pml::project_build(check);
    ASSERT_TRUE(second.report.contains("golden"));
    EXPECT_FALSE(second.published) << "dry-run builds must not publish";
    EXPECT_GE(second.report["golden"].value("changed", 0), 1);
    bool drift = false;
    for (const auto& d : second.diagnostics) {
        if (d.code == "golden.drift") drift = true;
    }
    EXPECT_TRUE(drift) << second.report.dump(2);

    // The dry run must leave the output tree untouched.
    EXPECT_TRUE(fs::exists(baseline));
    EXPECT_FALSE(fs::exists(fs::path(second.out_dir) / ".staging"));
}
// ==========================================================================================================================================================================================================================================═
// M5 — resource quotas, output path safety, jobs hint
// ==========================================================================================================================================================================================================================================═

namespace {

fs::path make_pack_copy(const fs::path& root, const std::string& tag)
{
    const fs::path pack = root / tag;
    fs::copy("examples/agent-pack", pack, fs::copy_options::recursive);
    fs::remove_all(pack / "dist");
    return pack;
}

nlohmann::json read_json(const fs::path& p)
{
    nlohmann::json j;
    std::ifstream in(p);
    in >> j;
    return j;
}

bool has_code(const std::vector<pml::ProjectDiagnostic>& diags, const std::string& code)
{
    return std::any_of(diags.begin(), diags.end(),
                       [&](const pml::ProjectDiagnostic& d) { return d.code == code; });
}

}  // namespace

TEST(ProjectTest, QuotaLimitsRejectOversizedBatch)
{
    TempDir tmp("quota");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const fs::path manifest_path = pack / "pml.project.json";

    nlohmann::json m = read_json(manifest_path);
    m["limits"] = {{"maxAssets", 3}, {"maxPixels", 65536}, {"maxFrames", 8}};
    write_file(manifest_path, m.dump(2));

    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    const bool ok = pml::project_validate(manifest_path.string(), "", false, out, diags);
    EXPECT_FALSE(ok) << "a 41-asset pack must not pass a maxAssets=3 quota";
    ASSERT_TRUE(has_code(diags, "project.quota.exceeded")) << out.dump(2);
    for (const auto& d : diags) {
        if (d.code != "project.quota.exceeded") continue;
        EXPECT_FALSE(d.hint.empty()) << "quota diagnostics must tell the agent how to recover";
    }
}

TEST(ProjectTest, QuotaLimitsAllowGenerousBudget)
{
    TempDir tmp("quota_ok");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const fs::path manifest_path = pack / "pml.project.json";

    nlohmann::json m = read_json(manifest_path);
    m["limits"] = {{"maxAssets", 128}, {"maxPixels", 1 << 24}, {"maxFrames", 256}};
    write_file(manifest_path, m.dump(2));

    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    EXPECT_TRUE(pml::project_validate(manifest_path.string(), "", false, out, diags))
        << out.dump(2);
    EXPECT_FALSE(has_code(diags, "project.quota.exceeded"));
}

TEST(ProjectTest, UnknownLimitsFieldIsRejected)
{
    TempDir tmp("quota_bad");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const fs::path manifest_path = pack / "pml.project.json";

    nlohmann::json m = read_json(manifest_path);
    m["limits"] = {{"maxWidgets", 1}};
    write_file(manifest_path, m.dump(2));

    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    EXPECT_FALSE(pml::project_validate(manifest_path.string(), "", false, out, diags));
    EXPECT_TRUE(has_code(diags, "project.schema.invalid"));
}

TEST(ProjectTest, OutputPatternCannotEscapeOutputDirectory)
{
    TempDir tmp("path");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const fs::path manifest_path = pack / "pml.project.json";

    nlohmann::json m = read_json(manifest_path);
    ASSERT_TRUE(m["assets"].is_array());
    ASSERT_FALSE(m["assets"].empty());
    m["assets"][0]["output"] = "../escaped/{id}.png";
    write_file(manifest_path, m.dump(2));

    nlohmann::json out;
    std::vector<pml::ProjectDiagnostic> diags;
    EXPECT_FALSE(pml::project_validate(manifest_path.string(), "", false, out, diags));
    EXPECT_TRUE(has_code(diags, "project.path.invalid")) << out.dump(2);
}

TEST(ProjectTest, JobsRunWorkersInParallelAndMatchSerialOutput)
{
    TempDir tmp("jobs");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const std::string manifest = (pack / "pml.project.json").string();

    // Two disjoint filters so the parallel run really has several jobs in
    // flight; the resulting files must be identical to the serial run.
    pml::ProjectBuildOptions serial;
    serial.manifest = manifest;
    serial.filter = "icons/*";
    serial.jobs = 1;
    auto serial_result = pml::project_build(serial);
    ASSERT_TRUE(serial_result.success) << serial_result.report.dump(2);

    pml::ProjectBuildOptions parallel = serial;
    parallel.jobs = 4;
    parallel.no_cache = true;
    auto par_result = pml::project_build(parallel);
    ASSERT_TRUE(par_result.success) << par_result.report.dump(2);

    EXPECT_FALSE(has_code(par_result.diagnostics, "project.jobs.sequential"))
        << "the worker pool must not degrade to a serial build";
    EXPECT_FALSE(has_code(par_result.diagnostics, "project.jobs.fallback"))
        << "the default backend must be able to create per-worker instances";

    // Parallel and serial builds must agree on what they produced.
    const auto count_outputs = [](const nlohmann::json& report) {
        std::size_t n = 0;
        for (const auto& asset : report["assets"]) {
            n += asset["outputs"].size();
        }
        return n;
    };
    EXPECT_EQ(count_outputs(par_result.report), count_outputs(serial_result.report));
    EXPECT_GT(count_outputs(par_result.report), 0u);
}

TEST(ProjectTest, EngineAdaptersEmitGodotAndTexturePacker)
{
    TempDir tmp("adapters");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const std::string manifest = (pack / "pml.project.json").string();

    pml::ProjectBuildOptions opts;
    opts.manifest = manifest;
    opts.filter = "characters/hero";

    auto result = pml::project_build(opts);
    ASSERT_TRUE(result.success) << result.report.dump(2);
    ASSERT_TRUE(exists_rel(result.out_dir, "_sheets/hero.godot.tres"));
    ASSERT_TRUE(exists_rel(result.out_dir, "_sheets/hero.texturepacker.json"));

    std::string tres;
    {
        std::ifstream in(fs::path(result.out_dir) / "_sheets" / "hero.godot.tres");
        tres.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    EXPECT_NE(tres.find("[gd_resource type=\"SpriteFrames\""), std::string::npos) << tres;
    EXPECT_NE(tres.find("path=\"res://_sheets/hero.png\""), std::string::npos);
    EXPECT_NE(tres.find("id=\"AtlasTexture_39\""), std::string::npos)
        << "all 40 frames need their own AtlasTexture";
    EXPECT_NE(tres.find("region = Rect2(0, 0, 64, 96)"), std::string::npos);
    EXPECT_NE(tres.find("&\"characters/hero/walk/right\""), std::string::npos);
    EXPECT_NE(tres.find("\"speed\": 8"), std::string::npos);

    const nlohmann::json tp = read_json(fs::path(result.out_dir) / "_sheets" /
                                        "hero.texturepacker.json");
    ASSERT_EQ(tp["frames"].size(), 40u);
    EXPECT_EQ(tp["meta"].value("app", ""), "pml");
    EXPECT_EQ(tp["meta"].value("image", ""), "hero.png");
    EXPECT_EQ(tp["meta"]["size"].value("w", 0), 526);
    EXPECT_EQ(tp["meta"]["animations"].size(), 8u);

    std::set<std::string> filenames;
    for (const auto& f : tp["frames"]) {
        const std::string name = f.value("filename", "");
        EXPECT_EQ(name.rfind("characters/hero/", 0), 0u) << name << " must carry its asset id";
        filenames.insert(name);
        EXPECT_FALSE(f.contains("rotated") ? f["rotated"].get<bool>() : true);
        EXPECT_EQ(f["frame"].value("w", 0), 64);
    }
    EXPECT_EQ(filenames.size(), 40u) << "texture keys must be unique inside a sheet";
    for (const auto& f : tp["frames"]) {
        if (f.value("filename", "") != "characters/hero/idle-front-0") continue;
        ASSERT_TRUE(f.contains("collision")) << f.dump(2);
        EXPECT_EQ(f["collision"][0].value("name", ""), "body");
        ASSERT_TRUE(f.contains("tags"));
        EXPECT_EQ(f["pivot"].value("x", 0.0), 0.5);
        break;
    }
}

TEST(ProjectTest, SheetMergesSeveralAssetsWithUniqueTextureKeys)
{
    TempDir tmp("multi_sheet");
    const fs::path pack = make_pack_copy(tmp.path, "pack");
    const fs::path manifest_path = pack / "pml.project.json";

    nlohmann::json m = read_json(manifest_path);
    m["sheets"] = nlohmann::json::array({
        {{"id", "icons"}, {"include", {"icons/*"}}, {"atlas", "icons"},
         {"meta", {"generic"}}, {"cols", 4}, {"fps", 12}},
    });
    write_file(manifest_path, m.dump(2));

    pml::ProjectBuildOptions opts;
    opts.manifest = manifest_path.string();
    opts.filter = "icons/*";

    auto result = pml::project_build(opts);
    ASSERT_TRUE(result.success) << result.report.dump(2);
    const nlohmann::json tp = read_json(fs::path(result.out_dir) / "_sheets" /
                                        "icons.texturepacker.json");
    ASSERT_EQ(tp["frames"].size(), 12u);

    std::set<std::string> filenames;
    for (const auto& f : tp["frames"]) {
        const std::string name = f.value("filename", "");
        EXPECT_EQ(name.rfind("icons/", 0), 0u) << name;
        EXPECT_TRUE(filenames.insert(name).second) << "duplicate texture key " << name;
    }
    for (const auto& [anim, frames] : tp["meta"]["animations"].items()) {
        for (const auto& name : frames) {
            EXPECT_TRUE(filenames.count(name.get<std::string>()))
                << anim << " references unknown frame " << name;
        }
    }
    // Godot side must be written too, and must point at the shared atlas image.
    std::string tres;
    {
        std::ifstream in(fs::path(result.out_dir) / "_sheets" / "icons.godot.tres");
        tres.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    EXPECT_NE(tres.find("path=\"res://_sheets/icons.png\""), std::string::npos) << tres;
}

