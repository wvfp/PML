// ==========================================================================================================================================================================================================================================═
// PML Project M4 tests — rule engine and golden baseline.
//
// The rule engine is pure (pixels in, diagnostics out), so these tests build
// synthetic frames instead of driving the renderer. Deliberately broken input
// is the point: every case asserts that a specific bad artwork is caught.
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/project/baseline.h"
#include "pml/project/rules.h"
#include "pml/sprites/style_pack.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag)
    {
        auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("pml_rules_test_" + tag + "_" + std::to_string(stamp));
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

pml::StylePack make_style(bool anti_alias)
{
    pml::StylePack s;
    s.name = "test";
    s.tokens = nlohmann::json{{"shape", {{"antiAlias", anti_alias}}}};
    return s;
}

struct Canvas {
    int w, h;
    std::vector<std::uint8_t> px;
    Canvas(int width, int height) : w(width), h(height), px(static_cast<std::size_t>(w) * h * 4, 0) {}
    void set(int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255)
    {
        auto i = (static_cast<std::size_t>(y) * w + x) * 4;
        px[i + 0] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = a;
    }
    void fill_rect(int x0, int y0, int x1, int y1, std::uint8_t v)
    {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) set(x, y, v, v, v);
    }
};

pml::RuleFrame frame_from(const Canvas& c, int index = 0, const std::string& sha = "",
                          const std::string& state = "", const std::string& direction = "")
{
    pml::RuleFrame f;
    f.index = index;
    f.width = c.w;
    f.height = c.h;
    f.rgba = c.px.data();
    f.sha256 = sha;
    f.state = state;
    f.direction = direction;
    f.name = "f" + std::to_string(index);
    return f;
}

pml::RuleAsset make_asset(const std::string& family, int w = 16, int h = 16)
{
    pml::RuleAsset a;
    a.asset_id = family + "/thing";
    a.display_id = family + "/thing";
    a.family = family;
    a.file = "thing.template.json";
    a.width = w;
    a.height = h;
    a.pivot_x = 0.5;
    a.pivot_y = 1.0;
    return a;
}

bool has_code(const std::vector<pml::ProjectDiagnostic>& diags, const std::string& code)
{
    return std::any_of(diags.begin(), diags.end(),
                       [&](const pml::ProjectDiagnostic& d) { return d.code == code; });
}

const pml::ProjectDiagnostic* find_code(const std::vector<pml::ProjectDiagnostic>& diags,
                                       const std::string& code)
{
    for (const auto& d : diags) if (d.code == code) return &d;
    return nullptr;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------
// Image rules
// ---------------------------------------------------------------------------------------------------

TEST(RuleEngineTest, TinySilhouetteTriggersCoverage)
{
    Canvas c(32, 32);
    c.fill_rect(15, 15, 16, 16, 200);  // 4 pixels out of 1024
    auto diags = pml::run_asset_rules(make_asset("icons", 32, 32), {frame_from(c)}, make_style(true), {});
    const auto* d = find_code(diags, "image.coverage");
    ASSERT_NE(d, nullptr) << "expected image.coverage";
    EXPECT_EQ(d->severity, "warning");
    EXPECT_EQ(d->rule, "image.coverage");
    EXPECT_NE(d->message.find("icons/thing"), std::string::npos);
    EXPECT_FALSE(d->hint.empty());
}

TEST(RuleEngineTest, PropFloatingAbovePivotTriggersGrounding)
{
    Canvas c(32, 32);
    c.fill_rect(8, 2, 24, 12, 180);  // bottom at y=12, pivot baseline is y=32
    auto diags = pml::run_asset_rules(make_asset("props", 32, 32), {frame_from(c)}, make_style(true), {});
    EXPECT_TRUE(has_code(diags, "image.grounding"));
}

TEST(RuleEngineTest, GroundedPropPasses)
{
    Canvas c(32, 32);
    c.fill_rect(8, 10, 24, 31, 180);  // touches the bottom row
    auto diags = pml::run_asset_rules(make_asset("props", 32, 32), {frame_from(c)}, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "image.grounding"));
}

TEST(RuleEngineTest, TileWithHardBorderSeamIsCaught)
{
    Canvas c(32, 32);
    c.fill_rect(0, 0, 31, 31, 120);
    // Bright band only on the right edge: wrapping leaves a hard seam.
    c.fill_rect(30, 0, 31, 31, 250);
    c.fill_rect(0, 0, 1, 31, 120);
    auto diags = pml::run_asset_rules(make_asset("tiles", 32, 32), {frame_from(c)}, make_style(true), {});
    EXPECT_TRUE(has_code(diags, "image.seam"));
}

TEST(RuleEngineTest, FlatTileWithoutSeamPasses)
{
    Canvas c(32, 32);
    c.fill_rect(0, 0, 31, 31, 120);
    for (int y = 0; y < 32; y += 4) c.fill_rect(0, y, 31, y, 100);  // horizontal stripes wrap cleanly
    auto diags = pml::run_asset_rules(make_asset("tiles", 32, 32), {frame_from(c)}, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "image.seam"));
}

TEST(RuleEngineTest, BlendedPixelsInPixelStyleAreCaught)
{
    Canvas c(16, 16);
    c.fill_rect(2, 2, 13, 13, 200);
    c.set(7, 7, 255, 0, 0, 128);  // half-transparent pixel
    auto diags = pml::run_asset_rules(make_asset("icons"), {frame_from(c)}, make_style(false), {});
    const auto* d = find_code(diags, "image.anti_alias");
    ASSERT_NE(d, nullptr);
    EXPECT_NE(d->message.find("1 partially transparent"), std::string::npos);
}

TEST(RuleEngineTest, BlendedPixelsAllowedWhenAntiAliasIsOn)
{
    Canvas c(16, 16);
    c.fill_rect(2, 2, 13, 13, 200);
    c.set(7, 7, 255, 0, 0, 128);
    auto diags = pml::run_asset_rules(make_asset("icons"), {frame_from(c)}, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "image.anti_alias"));
}

// ---------------------------------------------------------------------------------------------------
// Animation rules
// ---------------------------------------------------------------------------------------------------

TEST(RuleEngineTest, DuplicateFramesAreAggregated)
{
    Canvas a(16, 16), b(16, 16);
    a.fill_rect(2, 2, 13, 13, 100);
    b.fill_rect(2, 2, 13, 13, 100);
    auto fa = frame_from(a, 0, "same");
    auto fb = frame_from(b, 1, "same");
    auto diags = pml::run_asset_rules(make_asset("characters"), {fa, fb}, make_style(true), {});
    int count = 0;
    for (const auto& d : diags) if (d.code == "animation.duplicate") ++count;
    EXPECT_EQ(count, 1) << "duplicate pairs should fold into one diagnostic";
    EXPECT_TRUE(has_code(diags, "animation.loop") == false) << "identical frames loop trivially";
}

TEST(RuleEngineTest, LoopSeamIsCaught)
{
    Canvas a(16, 16), b(16, 16);
    a.fill_rect(1, 1, 6, 6, 90);
    b.fill_rect(9, 9, 14, 14, 220);
    auto fa = frame_from(a, 0, "a");
    auto fb = frame_from(b, 1, "b");
    auto fc = frame_from(b, 2, "b2");
    pml::RuleAsset asset = make_asset("vfx");
    asset.loop = true;
    auto diags = pml::run_asset_rules(asset, {fa, fb, fc}, make_style(true), {});
    EXPECT_TRUE(has_code(diags, "animation.loop"));
}

TEST(RuleEngineTest, OneShotEffectSkipsLoopCheck)
{
    Canvas a(16, 16), b(16, 16);
    a.fill_rect(1, 1, 6, 6, 90);
    b.fill_rect(9, 9, 14, 14, 220);
    auto fa = frame_from(a, 0, "a");
    auto fb = frame_from(b, 1, "b");
    auto fc = frame_from(b, 2, "b2");
    pml::RuleAsset asset = make_asset("vfx");
    asset.loop = false;
    auto diags = pml::run_asset_rules(asset, {fa, fb, fc}, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "animation.loop"));
}

TEST(RuleEngineTest, LoopSeamIsCheckedPerDirectionNotAcrossDirections)
{
    // One atlas, two directions: wrapping "front" into "back" is meaningless, so
    // each direction has to close its own cycle. Statics per direction loop
    // trivially even though the last frame looks nothing like the first.
    std::vector<Canvas> front(3, Canvas(24, 24)), back(3, Canvas(24, 24));
    for (auto& c : front) c.fill_rect(2, 2, 8, 8, 100);
    for (auto& c : back) c.fill_rect(14, 14, 20, 20, 200);

    std::vector<pml::RuleFrame> frames;
    for (int i = 0; i < 3; ++i) frames.push_back(frame_from(front[i], i, "", "idle", "front"));
    for (int i = 0; i < 3; ++i) frames.push_back(frame_from(back[i], i + 3, "", "idle", "back"));

    pml::RuleAsset asset = make_asset("characters", 24, 24);
    asset.loop = true;
    auto diags = pml::run_asset_rules(asset, frames, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "animation.loop")) << "directions must not be compared with each other";
}

TEST(RuleEngineTest, LoopSeamAcceptsASymmetricCycle)
{
    // A walk cycle whose wrap step is as large as every other step is closed; the
    // seam is judged against the cycle's own median step, not against zero.
    std::vector<Canvas> frames_px(4, Canvas(32, 32));
    const int offsets[4] = {0, 6, 0, -6};
    for (int i = 0; i < 4; ++i) {
        frames_px[i].fill_rect(10 + offsets[i], 10, 17 + offsets[i], 17, 180);
    }
    std::vector<pml::RuleFrame> frames;
    for (int i = 0; i < 4; ++i) frames.push_back(frame_from(frames_px[i], i, "", "walk", "front"));

    pml::RuleAsset asset = make_asset("characters", 32, 32);
    asset.loop = true;
    auto diags = pml::run_asset_rules(asset, frames, make_style(true), {});
    EXPECT_FALSE(has_code(diags, "animation.loop"));
}

TEST(RuleEngineTest, LoopSeamWithOneOutlierFrameIsStillCaught)
{
    // Four near-identical frames plus one that jumps: the median step stays tiny,
    // so the single big transition cannot excuse the wrap.
    std::vector<Canvas> frames_px(5, Canvas(32, 32));
    for (int i = 0; i < 4; ++i) frames_px[i].fill_rect(4, 4, 11, 11, 100);
    frames_px[4].fill_rect(20, 20, 30, 30, 240);
    std::vector<pml::RuleFrame> frames;
    for (int i = 0; i < 5; ++i) frames.push_back(frame_from(frames_px[i], i, "", "hit", "front"));

    pml::RuleAsset asset = make_asset("vfx", 32, 32);
    asset.loop = true;
    auto diags = pml::run_asset_rules(asset, frames, make_style(true), {});
    const auto* d = find_code(diags, "animation.loop");
    ASSERT_NE(d, nullptr);
    EXPECT_NE(d->message.find("median step"), std::string::npos);
}

TEST(RuleEngineTest, BoundsJitterIsCaughtForCharacters)
{
    Canvas a(32, 32), b(32, 32);
    a.fill_rect(2, 2, 10, 10, 100);
    b.fill_rect(20, 2, 28, 10, 100);
    auto fa = frame_from(a, 0, "a");
    auto fb = frame_from(b, 1, "b");
    auto diags = pml::run_asset_rules(make_asset("characters", 32, 32), {fa, fb}, make_style(true), {});
    EXPECT_TRUE(has_code(diags, "animation.jitter"));
}

TEST(RuleEngineTest, ZeroDurationIsAnError)
{
    Canvas a(16, 16);
    a.fill_rect(2, 2, 13, 13, 100);
    auto f = frame_from(a);
    f.duration = 0.0;
    auto diags = pml::run_asset_rules(make_asset("icons"), {f}, make_style(true), {});
    const auto* d = find_code(diags, "animation.duration");
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->severity, "error");
}

// ---------------------------------------------------------------------------------------------------
// Metadata rules
// ---------------------------------------------------------------------------------------------------

TEST(RuleEngineTest, PivotOutsideUnitSquareIsAnError)
{
    Canvas a(16, 16);
    a.fill_rect(2, 2, 13, 13, 100);
    pml::RuleAsset asset = make_asset("icons");
    asset.pivot_y = 1.4;
    auto diags = pml::run_asset_rules(asset, {frame_from(a)}, make_style(true), {});
    const auto* d = find_code(diags, "metadata.pivot");
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->severity, "error");
}

TEST(RuleEngineTest, EmptyAndEscapingCollisionBoxesAreCaught)
{
    Canvas a(16, 16);
    a.fill_rect(2, 2, 13, 13, 100);
    pml::RuleAsset asset = make_asset("props");
    asset.collision.push_back({"empty", 1, 1, 0, 4});
    asset.collision.push_back({"outside", 10, 10, 20, 20});
    auto diags = pml::run_asset_rules(asset, {frame_from(a)}, make_style(true), {});
    int count = 0;
    for (const auto& d : diags) if (d.code == "metadata.collision") { ++count; EXPECT_EQ(d.severity, "error"); }
    EXPECT_EQ(count, 2);
}

TEST(RuleEngineTest, DuplicateFrameNamesAndSizeMismatchAreCaught)
{
    Canvas a(16, 16);
    a.fill_rect(2, 2, 13, 13, 100);
    auto f0 = frame_from(a, 0, "a");
    f0.name = "walk";
    auto f1 = frame_from(a, 1, "b");
    f1.name = "walk";
    auto diags = pml::run_asset_rules(make_asset("characters"), {f0, f1}, make_style(true), {});
    EXPECT_TRUE(has_code(diags, "metadata.frame_name"));

    auto f2 = frame_from(a, 0, "a");
    f2.width = 8;
    auto diags2 = pml::run_asset_rules(make_asset("characters"), {f2}, make_style(true), {});
    EXPECT_TRUE(has_code(diags2, "metadata.frame_size"));
}

TEST(RuleEngineTest, DisablingRuleGroupsSilencesEverything)
{
    Canvas a(32, 32);
    a.fill_rect(2, 2, 4, 4, 100);
    pml::RuleSettings off;
    off.image = off.animation = off.metadata = false;
    auto diags = pml::run_asset_rules(make_asset("props", 32, 32), {frame_from(a)}, make_style(true), off);
    EXPECT_TRUE(diags.empty());
}

// ---------------------------------------------------------------------------------------------------
// Golden baseline
// ---------------------------------------------------------------------------------------------------

TEST(BaselineTest, RoundTripAndCompare)
{
    TempDir tmp("baseline");
    pml::Baseline base;
    base.project = "demo";
    base.pml_version = "test";
    base.entries["assets/a.png"] = {"icons/a", "aaaa", 16, 16};
    base.entries["assets/b.png"] = {"icons/b", "bbbb", 16, 16};
    std::string err;
    ASSERT_TRUE(pml::baseline_save(tmp.path, base, err)) << err;
    ASSERT_TRUE(fs::exists(tmp.path / ".baseline" / "manifest.json"));

    pml::Baseline loaded;
    ASSERT_TRUE(pml::baseline_load(tmp.path, loaded, err)) << err;
    ASSERT_EQ(loaded.entries.size(), 2u);
    EXPECT_EQ(loaded.entries["assets/a.png"].sha256, "aaaa");
    EXPECT_EQ(loaded.project, "demo");

    std::map<std::string, pml::BaselineEntry> current;
    current["assets/a.png"] = {"icons/a", "aaaa", 16, 16};   // matched
    current["assets/b.png"] = {"icons/b", "cccc", 16, 16};   // drifted
    current["assets/c.png"] = {"icons/c", "dddd", 16, 16};   // new
    auto diff = pml::baseline_compare(loaded, current);
    EXPECT_EQ(diff.matched, 1);
    ASSERT_EQ(diff.changed.size(), 1u);
    EXPECT_EQ(diff.changed[0], "assets/b.png");
    ASSERT_EQ(diff.added.size(), 1u);
    ASSERT_EQ(diff.missing.size(), 0u);

    auto diags = pml::baseline_diagnostics(loaded, diff, "pml.project.json");
    EXPECT_TRUE(has_code(diags, "golden.drift"));
    EXPECT_TRUE(has_code(diags, "golden.new"));

    current.erase("assets/a.png");
    auto diff2 = pml::baseline_compare(loaded, current);
    ASSERT_EQ(diff2.missing.size(), 1u);
    EXPECT_TRUE(has_code(pml::baseline_diagnostics(loaded, diff2, "m"), "golden.stale"));
}

TEST(BaselineTest, MissingBaselineIsNotAnError)
{
    TempDir tmp("nobase");
    pml::Baseline base;
    std::string err;
    EXPECT_FALSE(pml::baseline_load(tmp.path, base, err));
    EXPECT_TRUE(err.empty()) << "a missing baseline must stay quiet, got: " << err;
}

TEST(BaselineTest, CorruptBaselineReportsError)
{
    TempDir tmp("badbase");
    fs::create_directories(tmp.path / ".baseline");
    std::ofstream(tmp.path / ".baseline" / "manifest.json") << "{ not json";
    pml::Baseline base;
    std::string err;
    EXPECT_FALSE(pml::baseline_load(tmp.path, base, err));
    EXPECT_FALSE(err.empty());
}