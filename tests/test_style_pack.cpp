// ==========================================================================================================================================================================================================================================═
// PML Project Style Packs (M1) — Google Test Suite
// ------------------------------------------------------------------------------------------------------------------------------------------------------------─
// Covers:
//   * pml.style/1 parsing/validation, extends chains (built-in bases + packs),
//     leaf inheritance, cycles and unknown parents
//   * styleOverrides with token existence and constraints.lock enforcement
//   * deterministic asset randomness matching PROJECT_FORMAT.md §2.4
//   * style-token / palette-role / palette-ramp / style-name / asset-id /
//     asset-seed / asset-rand* builtins, load-style-pack / use-style-pack
//   * legacy StyleRegistry / PaletteManager compatibility and projection
//   * basic style lint (off-palette pixels, maxColors, hardcoded colors)
//   * token-change propagation through a rendered template (Skia builds)
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/api/api.h"
#include "pml/sprites/style.h"
#include "pml/sprites/palette.h"
#include "pml/sprites/style_lint.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using nlohmann::json;

constexpr const char* kForestPath = "examples/agent-pack/styles/forest-cel.style.json";
constexpr const char* kPixelPath = "examples/agent-pack/styles/dungeon-pixel.style.json";
constexpr const char* kFlatPath = "examples/agent-pack/styles/clean-flat.style.json";

json parse(const char* text) {
    return json::parse(text);
}

template<typename T>
bool expect_failure_contains(const pml::Result<T>& r, const std::string& needle) {
    if (r.has_value()) {
        ADD_FAILURE() << "expected failure containing '" << needle << "'";
        return false;
    }
    if (r.error().message.find(needle) == std::string::npos) {
        ADD_FAILURE() << "error '" << r.error().message << "' does not contain '" << needle << "'";
        return false;
    }
    return true;
}

// Independent reference implementation of the FNV-1a spec from PROJECT_FORMAT.md §2.4.
std::uint64_t spec_hash64(const std::string& asset_id, const std::string& variant_id,
                          const std::string& style_name, std::int64_t seed, const std::string& salt) {
    std::uint64_t h = 14695981039346656037ULL;
    auto mix = [&h](const std::string& bytes) {
        for (unsigned char c : bytes) {
            h ^= c;
            h *= 1099511628211ULL;
        }
    };
    mix(std::string("pml.rand/1", 10) + std::string(1, '\0'));
    mix(asset_id);
    mix(std::string(1, '\0'));
    mix(variant_id);
    mix(std::string(1, '\0'));
    mix(style_name);
    mix(std::string(1, '\0'));
    mix(std::to_string(seed));
    mix(std::string(1, '\0'));
    mix(salt);
    return h;
}

} // namespace

// ==========================================================================================================================================================================================================================================═
// Fixture — fresh runtime + context scope per test (isolated StyleRegistry)
// ==========================================================================================================================================================================================================================================═

class StylePackTest : public ::testing::Test {
protected:
    pml::PMLRuntime rt;
    pml::PMLContextScope scope{rt.context()};

    pml::StyleRegistry& reg() { return pml::StyleRegistry::instance(); }

    void load_reference_packs() {
        for (const char* path : {kForestPath, kPixelPath, kFlatPath}) {
            auto name = reg().load_style_pack_file(path);
            ASSERT_TRUE(name.has_value()) << name.error().message;
        }
    }
};

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Parsing & reference packs
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, LoadsReferenceStylePacks) {
    load_reference_packs();
    auto names = reg().style_pack_names();
    ASSERT_EQ(names.size(), 3u);
    EXPECT_EQ(names[0], "clean-flat");
    EXPECT_EQ(names[1], "dungeon-pixel");
    EXPECT_EQ(names[2], "forest-cel");

    // ---- forest-cel extends cel ---------------------------------------------------------------
    auto forest = reg().resolve_style_pack("forest-cel");
    ASSERT_TRUE(forest.has_value()) << forest.error().message;
    EXPECT_EQ(forest->base, "cel");
    ASSERT_EQ(forest->extends.size(), 1u);
    EXPECT_EQ(forest->extends[0], "cel");
    EXPECT_EQ(forest->description,
              "Warm forest adventure style: dark teal outline, cel shading, top-left light, organic leaf motifs.");
    EXPECT_EQ(forest->version, "0.1.0");
    EXPECT_EQ(forest->token("palette.outline")->get<std::string>(), "#1a2230");
    EXPECT_EQ(forest->token("shape.outlineWidth")->get<double>(), 2.0);
    EXPECT_EQ(forest->token("shape.cornerRadius")->get<double>(), 3.0);
    EXPECT_EQ(forest->token("shape.pixelGrid")->get<int>(), 1);
    EXPECT_TRUE(forest->token("shape.antiAlias")->get<bool>());
    EXPECT_DOUBLE_EQ((*forest->token("light.direction"))[0].get<double>(), 0.3);
    EXPECT_DOUBLE_EQ((*forest->token("light.direction"))[1].get<double>(), -0.7);
    EXPECT_DOUBLE_EQ(forest->token("light.shadowOpacity")->get<double>(), 0.25);
    EXPECT_EQ(forest->token("detail.motif")->get<std::string>(), "leaf");
    EXPECT_EQ(forest->token("materials.wood.base")->get<std::string>(), "#9a7047");
    EXPECT_EQ(forest->token("materials.wood.highlight")->get<std::string>(), "#c9a06a");
    // Leaf inherited from cel: forest's "glass" omits metalness.
    EXPECT_DOUBLE_EQ(forest->token("materials.glass.metalness")->get<double>(), 0.0);
    EXPECT_EQ(forest->token("materials.glass.base")->get<std::string>(), "#7fb9d6");
    // Whole ui group inherited from cel.
    EXPECT_EQ(forest->token("ui.panelFill")->get<std::string>(), "#f2efe8");
    EXPECT_DOUBLE_EQ(forest->token("ui.fontScale")->get<double>(), 1.0);

    EXPECT_TRUE(forest->constraints.palette_only);
    ASSERT_TRUE(forest->constraints.margin.has_value());
    EXPECT_EQ(*forest->constraints.margin, 4);
    ASSERT_TRUE(forest->constraints.min_contrast.has_value());
    EXPECT_DOUBLE_EQ(*forest->constraints.min_contrast, 3.0);
    ASSERT_TRUE(forest->constraints.max_colors.has_value());
    EXPECT_EQ(*forest->constraints.max_colors, 24);
    EXPECT_TRUE(forest->is_locked("palette"));
    EXPECT_TRUE(forest->is_locked("light"));
    EXPECT_FALSE(forest->is_locked("shape"));
    EXPECT_FALSE(forest->is_locked("ui"));

    auto role = forest->palette_role("primary");
    ASSERT_TRUE(role.has_value());
    EXPECT_EQ(*role, "#4f9d69");
    auto ramp = forest->palette_ramp("leaf");
    ASSERT_TRUE(ramp.has_value());
    EXPECT_EQ(*ramp, (std::vector<std::string>{"#1d3b2a", "#2f6b44", "#63b56f", "#b9e3a0"}));

    // ---- dungeon-pixel extends pixel ----------------------------------------------------------
    auto pixel = reg().resolve_style_pack("dungeon-pixel");
    ASSERT_TRUE(pixel.has_value()) << pixel.error().message;
    EXPECT_EQ(pixel->base, "pixel");
    EXPECT_EQ(pixel->token("shape.outlineWidth")->get<double>(), 1.0);
    EXPECT_FALSE(pixel->token("shape.antiAlias")->get<bool>());
    EXPECT_EQ(pixel->token("detail.texture")->get<std::string>(), "dither");
    EXPECT_DOUBLE_EQ(pixel->token("materials.metal.metalness")->get<double>(), 0.7);
    EXPECT_EQ(pixel->token("materials.metal.highlight")->get<std::string>(), "#c3ccd8");
    ASSERT_TRUE(pixel->constraints.max_colors.has_value());
    EXPECT_EQ(*pixel->constraints.max_colors, 16);
    EXPECT_TRUE(pixel->is_locked("shape"));

    // ---- clean-flat extends flat --------------------------------------------------------------
    auto flat = reg().resolve_style_pack("clean-flat");
    ASSERT_TRUE(flat.has_value()) << flat.error().message;
    EXPECT_EQ(flat->base, "flat");
    EXPECT_EQ(flat->token("shape.cornerRadius")->get<double>(), 4.0);
    EXPECT_EQ(flat->token("ui.panelFill")->get<std::string>(), "#eef2f8");
    EXPECT_DOUBLE_EQ(flat->token("ui.cornerRadius")->get<double>(), 4.0);
    // Materials inherit from the flat built-in tree.
    EXPECT_EQ(flat->token("materials.metal.base")->get<std::string>(), "#9aa3b2");
    EXPECT_TRUE(flat->is_locked("ui"));
    EXPECT_TRUE(flat->is_locked("palette"));
    EXPECT_FALSE(flat->is_locked("shape"));
}

TEST_F(StylePackTest, BuiltinBaseTreesFollowLegacyPresets) {
    auto cel = reg().resolve_style_pack("cel");
    ASSERT_TRUE(cel.has_value()) << cel.error().message;
    EXPECT_EQ(cel->base, "cel");
    EXPECT_DOUBLE_EQ(cel->token("shape.outlineWidth")->get<double>(), 2.5);
    EXPECT_TRUE(cel->token("shape.antiAlias")->get<bool>());
    EXPECT_EQ(cel->token("palette.outline")->get<std::string>(), "#1a1a1a");

    auto pixel = reg().resolve_style_pack("pixel");
    ASSERT_TRUE(pixel.has_value()) << pixel.error().message;
    EXPECT_DOUBLE_EQ(pixel->token("shape.outlineWidth")->get<double>(), 1.0);
    EXPECT_FALSE(pixel->token("shape.antiAlias")->get<bool>());
    EXPECT_EQ(pixel->token("shape.pixelGrid")->get<int>(), 2);

    auto flat = reg().resolve_style_pack("flat");
    ASSERT_TRUE(flat.has_value()) << flat.error().message;
    EXPECT_DOUBLE_EQ(flat->token("shape.outlineWidth")->get<double>(), 0.0);

    auto missing = reg().resolve_style_pack("no-such-style");
    ASSERT_FALSE(missing.has_value());
    EXPECT_NE(missing.error().message.find("style.pack.unknown"), std::string::npos);
}

TEST_F(StylePackTest, PaletteColorsCollectsAllStyleColors) {
    load_reference_packs();
    auto forest = reg().resolve_style_pack("forest-cel");
    ASSERT_TRUE(forest.has_value());
    auto colors = forest->palette_colors();
    auto contains = [&](const std::string& c) {
        return std::find(colors.begin(), colors.end(), c) != colors.end();
    };
    EXPECT_TRUE(contains("#1a2230")); // palette.outline
    EXPECT_TRUE(contains("#4f9d69")); // palette.roles.primary
    EXPECT_TRUE(contains("#1d3b2a")); // palette.ramps.leaf stop 0
    EXPECT_TRUE(contains("#fff8d0")); // light.highlight
    EXPECT_TRUE(contains("#9a7047")); // materials.wood.base
    EXPECT_TRUE(contains("#f2efe8")); // ui.panelFill (inherited from cel)
    // Canonical lowercase + dedupe: #fff8d0 appears as both role highlight and light.highlight.
    EXPECT_EQ(std::count(colors.begin(), colors.end(), "#fff8d0"), 1);
    EXPECT_EQ(colors.size(), static_cast<size_t>(std::set<std::string>(colors.begin(), colors.end()).size()));

    // Shorthand hex colors are canonicalized.
    auto name = reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "short-hex",
        "palette": {"roles": {"primary": "#ABC"}}
    })"));
    ASSERT_TRUE(name.has_value()) << name.error().message;
    auto pack = reg().resolve_style_pack("short-hex");
    ASSERT_TRUE(pack.has_value());
    auto short_colors = pack->palette_colors();
    ASSERT_EQ(short_colors.size(), 1u);
    EXPECT_EQ(short_colors[0], "#aabbcc");
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Inheritance
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, ExtendsListOrderAndLeafInheritance) {
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-a", "extends": "cel",
        "shape": {"outlineWidth": 3, "cornerRadius": 5},
        "palette": {"roles": {"primary": "#111111"}},
        "detail": {"motif": "alpha"},
        "constraints": {"lock": ["palette"]}
    })")).has_value());
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-d",
        "shape": {"cornerRadius": 7}
    })")).has_value());
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-b", "extends": "pack-a",
        "palette": {"roles": {"primary": "#222222"}},
        "shape": {"antiAlias": false}
    })")).has_value());
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-e", "extends": ["pack-a", "pack-d"]
    })")).has_value());
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-f", "extends": ["pack-d", "pack-a"]
    })")).has_value());

    auto b = reg().resolve_style_pack("pack-b");
    ASSERT_TRUE(b.has_value()) << b.error().message;
    EXPECT_EQ(b->base, "cel"); // through pack-a -> cel
    EXPECT_EQ(b->token("shape.outlineWidth")->get<double>(), 3.0); // from pack-a
    EXPECT_FALSE(b->token("shape.antiAlias")->get<bool>());        // own override
    EXPECT_EQ(b->token("shape.cornerRadius")->get<double>(), 5.0); // from pack-a
    EXPECT_EQ(b->token("shape.pixelGrid")->get<int>(), 1);         // from cel
    EXPECT_EQ(b->token("palette.roles.primary")->get<std::string>(), "#222222");
    EXPECT_EQ(b->token("detail.motif")->get<std::string>(), "alpha");
    // Locks accumulate along the chain.
    EXPECT_TRUE(b->is_locked("palette"));

    // Later parents override earlier ones.
    auto e = reg().resolve_style_pack("pack-e");
    ASSERT_TRUE(e.has_value()) << e.error().message;
    EXPECT_EQ(e->token("shape.cornerRadius")->get<double>(), 7.0);
    EXPECT_EQ(e->token("shape.outlineWidth")->get<double>(), 3.0);
    EXPECT_TRUE(e->token("shape.antiAlias")->get<bool>());

    auto f = reg().resolve_style_pack("pack-f");
    ASSERT_TRUE(f.has_value()) << f.error().message;
    EXPECT_EQ(f->token("shape.cornerRadius")->get<double>(), 5.0);

    // Earlier pack keeps its own resolution; redefining a name invalidates the cache.
    auto a = reg().resolve_style_pack("pack-a");
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a->token("shape.cornerRadius")->get<double>(), 5.0);

    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "pack-a", "extends": "cel",
        "shape": {"cornerRadius": 9}
    })")).has_value());
    auto a2 = reg().resolve_style_pack("pack-a");
    ASSERT_TRUE(a2.has_value());
    EXPECT_EQ(a2->token("shape.cornerRadius")->get<double>(), 9.0);
    auto b2 = reg().resolve_style_pack("pack-b");
    ASSERT_TRUE(b2.has_value());
    EXPECT_EQ(b2->token("shape.cornerRadius")->get<double>(), 9.0); // dependent cache invalidated
}

TEST_F(StylePackTest, CycleAndUnknownParentAreErrors) {
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "cyc-x", "extends": "cyc-y"
    })")).has_value());
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "cyc-y", "extends": "cyc-x"
    })")).has_value());
    auto cyc = reg().resolve_style_pack("cyc-x");
    ASSERT_FALSE(cyc.has_value());
    EXPECT_NE(cyc.error().message.find("style.extends.cycle"), std::string::npos) << cyc.error().message;
    EXPECT_NE(cyc.error().message.find("cyc-x -> cyc-y -> cyc-x"), std::string::npos) << cyc.error().message;

    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "self-ish", "extends": "self-ish"
    })")).has_value());
    auto self = reg().resolve_style_pack("self-ish");
    ASSERT_FALSE(self.has_value());
    EXPECT_NE(self.error().message.find("style.extends.cycle"), std::string::npos);

    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "orphan", "extends": "missing-parent"
    })")).has_value());
    auto orphan = reg().resolve_style_pack("orphan");
    ASSERT_FALSE(orphan.has_value());
    EXPECT_NE(orphan.error().message.find("style.extends.unknown"), std::string::npos);
    EXPECT_NE(orphan.error().message.find("missing-parent"), std::string::npos);
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Validation
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, RejectsInvalidStylePacks) {
    struct Case {
        const char* label;
        const char* json_text;
        const char* expected;
    };
    const Case cases[] = {
        {"wrong schema", R"({"schema":"pml.style/2","name":"bad"})", "style.schema.invalid"},
        {"missing schema", R"({"name":"bad"})", "missing required field 'schema'"},
        {"missing name", R"({"schema":"pml.style/1"})", "missing required field 'name'"},
        {"bad name", R"({"schema":"pml.style/1","name":"BadName"})", "\"name\" must match"},
        {"reserved name", R"({"schema":"pml.style/1","name":"cel"})", "style.name.reserved"},
        {"root unknown field", R"({"schema":"pml.style/1","name":"bad","colour":{}})", "unknown field 'colour'"},
        {"shape typo", R"({"schema":"pml.style/1","name":"bad","shape":{"outlinWidth":2}})", "unknown field 'outlinWidth'"},
        {"bad color", R"({"schema":"pml.style/1","name":"bad","palette":{"roles":{"primary":"red"}}})", "must be a hex color"},
        {"short ramp", R"({"schema":"pml.style/1","name":"bad","palette":{"ramps":{"leaf":["#000000"]}}})", "at least 2 colors"},
        {"bad ramp stop", R"({"schema":"pml.style/1","name":"bad","palette":{"ramps":{"leaf":["#000000","#zzzzzz"]}}})", "must each be a hex color"},
        {"bad lock group", R"({"schema":"pml.style/1","name":"bad","constraints":{"lock":["grid"]}})", "unknown group 'grid'"},
        {"duplicate lock", R"({"schema":"pml.style/1","name":"bad","constraints":{"lock":["palette","palette"]}})", "duplicate 'palette'"},
        {"float pixelGrid", R"({"schema":"pml.style/1","name":"bad","shape":{"pixelGrid":1.5}})", "shape.pixelGrid must be an integer"},
        {"outline range", R"({"schema":"pml.style/1","name":"bad","shape":{"outlineWidth":100}})", "shape.outlineWidth"},
        {"font scale", R"({"schema":"pml.style/1","name":"bad","ui":{"fontScale":0}})", "ui.fontScale"},
        {"material unknown field", R"({"schema":"pml.style/1","name":"bad","materials":{"wood":{"sheen":1}}})", "unknown field 'sheen'"},
        {"bad version", R"({"schema":"pml.style/1","name":"bad","version":"1.0"})", "\"version\" must be a semantic version"},
        {"empty extends", R"({"schema":"pml.style/1","name":"bad","extends":[]})", "\"extends\" array must not be empty"},
    };
    for (const auto& c : cases) {
        auto r = reg().define_style_pack(parse(c.json_text), "test.json");
        if (r.has_value()) {
            ADD_FAILURE() << c.label << ": expected validation failure";
            continue;
        }
        EXPECT_NE(r.error().message.find(c.expected), std::string::npos)
            << c.label << ": " << r.error().message;
        EXPECT_NE(r.error().message.find("test.json"), std::string::npos) << c.label;
        EXPECT_TRUE(r.error().repair_hint.has_value()) << c.label;
    }

    // Valid minimal pack still loads.
    auto ok = reg().define_style_pack(parse(R"({"schema":"pml.style/1","name":"minimal"})"));
    ASSERT_TRUE(ok.has_value()) << ok.error().message;
}

TEST_F(StylePackTest, RejectsMalformedJsonFile) {
    const auto tmp = std::filesystem::temp_directory_path() / "pml_bad_style_pack.json";
    {
        std::ofstream out(tmp);
        out << "{ not json ";
    }
    auto r = reg().load_style_pack_file(tmp.string());
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("style.schema.invalid"), std::string::npos);
    std::error_code ec;
    std::filesystem::remove(tmp, ec);

    auto missing = reg().load_style_pack_file((tmp.string() + ".missing"));
    ASSERT_FALSE(missing.has_value());
    EXPECT_NE(missing.error().message.find("cannot read style pack"), std::string::npos);
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Overrides
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, OverridesApplyAndRespectLocks) {
    load_reference_packs();
    auto forest = reg().resolve_style_pack("forest-cel");
    ASSERT_TRUE(forest.has_value());

    // Unlocked groups can be overridden leaf-wise.
    auto r1 = pml::apply_style_overrides(*forest, json{{"shape.outlineWidth", 3},
                                                        {"materials.wood.base", "#123456"},
                                                        {"ui.cornerRadius", 5}});
    ASSERT_TRUE(r1.has_value()) << r1.error().message;
    EXPECT_EQ(r1->token("shape.outlineWidth")->get<double>(), 3.0);
    EXPECT_EQ(r1->token("materials.wood.base")->get<std::string>(), "#123456");
    EXPECT_EQ(r1->token("materials.wood.highlight")->get<std::string>(), "#c9a06a"); // siblings untouched
    EXPECT_EQ(r1->token("ui.cornerRadius")->get<double>(), 5.0);
    EXPECT_EQ(r1->name, "forest-cel");
    // Original pack untouched.
    EXPECT_EQ(forest->token("shape.outlineWidth")->get<double>(), 2.0);

    // Locked groups are rejected.
    auto locked_palette = pml::apply_style_overrides(*forest, json{{"palette.roles.primary", "#ffffff"}});
    EXPECT_TRUE(expect_failure_contains(locked_palette, "style.override.locked"));
    auto locked_palette2 = pml::apply_style_overrides(*forest, json{{"palette.outline", "#ffffff"}});
    EXPECT_TRUE(expect_failure_contains(locked_palette2, "style.override.locked"));
    auto locked_light = pml::apply_style_overrides(*forest, json{{"light.highlight", "#ffffff"}});
    EXPECT_TRUE(expect_failure_contains(locked_light, "style.override.locked"));

    // Unknown paths and nonexistent keys.
    auto unknown_path = pml::apply_style_overrides(*forest, json{{"shape.foo", 1}});
    EXPECT_TRUE(expect_failure_contains(unknown_path, "style.token.unknown"));
    auto unknown_role = pml::apply_style_overrides(*forest, json{{"palette.roles.nonexistent", "#ffffff"}});
    EXPECT_TRUE(expect_failure_contains(unknown_role, "style.token.unknown"));
    auto unknown_material = pml::apply_style_overrides(*forest, json{{"materials.unobtainium.base", "#ffffff"}});
    EXPECT_TRUE(expect_failure_contains(unknown_material, "style.token.unknown"));
    // Constraints are not overridable via styleOverrides.
    auto constraint = pml::apply_style_overrides(*forest, json{{"constraints.margin", 0}});
    EXPECT_TRUE(expect_failure_contains(constraint, "style.token.unknown"));

    // Bad values.
    auto bad_color = pml::apply_style_overrides(*forest, json{{"materials.wood.base", "brown"}});
    EXPECT_TRUE(expect_failure_contains(bad_color, "style.schema.invalid"));
    auto bad_number = pml::apply_style_overrides(*forest, json{{"shape.outlineWidth", 1000}});
    EXPECT_TRUE(expect_failure_contains(bad_number, "style.schema.invalid"));
    auto bad_ramp = pml::apply_style_overrides(*forest, json{{"palette.ramps.nature", json::array({"#000000"})}});
    // Runs palette lock check only after value validation passes; single stop fails validation first.
    EXPECT_TRUE(expect_failure_contains(bad_ramp, "style.schema.invalid"));

    // Pack-specific locks.
    auto pixel = reg().resolve_style_pack("dungeon-pixel");
    ASSERT_TRUE(pixel.has_value());
    auto locked_shape = pml::apply_style_overrides(*pixel, json{{"shape.cornerRadius", 2}});
    EXPECT_TRUE(expect_failure_contains(locked_shape, "style.override.locked"));
    auto allowed_detail = pml::apply_style_overrides(*pixel, json{{"detail.density", 0.9}});
    ASSERT_TRUE(allowed_detail.has_value()) << allowed_detail.error().message;
    EXPECT_EQ(allowed_detail->token("detail.density")->get<double>(), 0.9);

    auto flat = reg().resolve_style_pack("clean-flat");
    ASSERT_TRUE(flat.has_value());
    auto locked_ui = pml::apply_style_overrides(*flat, json{{"ui.cornerRadius", 2}});
    EXPECT_TRUE(expect_failure_contains(locked_ui, "style.override.locked"));
    auto allowed_shape = pml::apply_style_overrides(*flat, json{{"shape.cornerRadius", 6}});
    ASSERT_TRUE(allowed_shape.has_value()) << allowed_shape.error().message;

    // effective_style_pack combines resolve + overrides; invalid overrides fail cleanly.
    auto eff = reg().effective_style_pack("forest-cel", json{{"shape.outlineWidth", 4}});
    ASSERT_TRUE(eff.has_value());
    EXPECT_EQ(eff->token("shape.outlineWidth")->get<double>(), 4.0);
    auto eff_bad = reg().effective_style_pack("forest-cel", json{{"palette.outline", "#000000"}});
    EXPECT_TRUE(expect_failure_contains(eff_bad, "style.override.locked"));
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Builtins: token access
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, TokenBuiltinsReadActiveStyle) {
    load_reference_packs();
    ASSERT_TRUE(pml::select_style_pack("forest-cel").has_value());

    auto ow = rt.execute("(style-token \"shape.outlineWidth\")");
    ASSERT_TRUE(ow.success) << (ow.error ? ow.error->dump() : "");
    EXPECT_EQ(ow.value.get<int64_t>(), 2);

    auto dir = rt.execute("(style-token \"light.direction\")");
    ASSERT_TRUE(dir.success);
    ASSERT_TRUE(dir.value.is_array());
    ASSERT_EQ(dir.value.size(), 2u);
    EXPECT_DOUBLE_EQ(dir.value[0].get<double>(), 0.3);
    EXPECT_DOUBLE_EQ(dir.value[1].get<double>(), -0.7);

    auto mat = rt.execute("(style-token \"materials.wood.base\")");
    ASSERT_TRUE(mat.success);
    EXPECT_EQ(mat.value.get<std::string>(), "#9a7047");

    auto flag = rt.execute("(style-token \"shape.antiAlias\")");
    ASSERT_TRUE(flag.success);
    EXPECT_TRUE(flag.value.get<bool>());

    auto role = rt.execute("(palette-role \"primary\")");
    ASSERT_TRUE(role.success);
    EXPECT_EQ(role.value.get<std::string>(), "#4f9d69");

    auto ramp = rt.execute("(palette-ramp \"leaf\")");
    ASSERT_TRUE(ramp.success);
    ASSERT_EQ(ramp.value.size(), 4u);
    EXPECT_EQ(ramp.value[0].get<std::string>(), "#1d3b2a");
    EXPECT_EQ(ramp.value[3].get<std::string>(), "#b9e3a0");

    auto stop = rt.execute("(list-ref (palette-ramp \"leaf\") 2)");
    ASSERT_TRUE(stop.success);
    EXPECT_EQ(stop.value.get<std::string>(), "#63b56f");

    auto name = rt.execute("(style-name)");
    ASSERT_TRUE(name.success);
    EXPECT_EQ(name.value.get<std::string>(), "forest-cel");

    // Inline token path in expressions works.
    auto expr = rt.execute("(+ (style-token \"shape.outlineWidth\") (palette-role \"accent\"))");
    ASSERT_FALSE(expr.success); // string + number type error, confirms values flow into expressions

    auto combined = rt.execute("(list (style-name) (palette-role \"danger\") (asset-seed) (asset-id))");
    ASSERT_TRUE(combined.success);
    EXPECT_EQ(combined.value[0].get<std::string>(), "forest-cel");
    EXPECT_EQ(combined.value[1].get<std::string>(), "#c9584c");
    EXPECT_EQ(combined.value[2].get<int64_t>(), 1);
    EXPECT_EQ(combined.value[3].get<std::string>(), "");
}

TEST_F(StylePackTest, TokenBuiltinsErrorCases) {
    // No active style yet.
    auto no_style = rt.execute("(style-token \"shape.outlineWidth\")");
    ASSERT_FALSE(no_style.success);
    EXPECT_NE((*no_style.error)["message"].get<std::string>().find("style.pack.missing"), std::string::npos);

    load_reference_packs();
    ASSERT_TRUE(pml::select_style_pack("forest-cel").has_value());

    auto unknown_token = rt.execute("(style-token \"shape.nope\")");
    ASSERT_FALSE(unknown_token.success);
    EXPECT_NE((*unknown_token.error)["message"].get<std::string>().find("style.token.unknown"), std::string::npos);

    auto object_token = rt.execute("(style-token \"palette\")");
    ASSERT_FALSE(object_token.success);
    EXPECT_NE((*object_token.error)["message"].get<std::string>().find("style.token.unknown"), std::string::npos);

    auto bad_role = rt.execute("(palette-role \"nonexistent\")");
    ASSERT_FALSE(bad_role.success);
    auto bad_role_msg = (*bad_role.error)["message"].get<std::string>();
    EXPECT_NE(bad_role_msg.find("style.palette.unmapped"), std::string::npos);
    EXPECT_NE((*bad_role.error)["hint"].get<std::string>().find("primary"), std::string::npos); // hint lists available roles

    auto bad_ramp = rt.execute("(palette-ramp \"nonexistent\")");
    ASSERT_FALSE(bad_ramp.success);
    EXPECT_NE((*bad_ramp.error)["message"].get<std::string>().find("style.palette.unmapped"), std::string::npos);

    auto bad_type = rt.execute("(style-token 42)");
    ASSERT_FALSE(bad_type.success);

    auto bad_arity = rt.execute("(palette-role)");
    ASSERT_FALSE(bad_arity.success);

    auto unknown_pack = rt.execute("(use-style-pack \"no-such-pack\")");
    ASSERT_FALSE(unknown_pack.success);
    EXPECT_NE((*unknown_pack.error)["message"].get<std::string>().find("style.pack.unknown"), std::string::npos);
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Deterministic randomness
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, AssetRandMatchesSpecFormula) {
    // Pure C++ spec check.
    pml::AssetBinding b;
    b.active = true;
    b.asset_id = "icons/potion";
    b.variant_id = "red";
    b.style_name = "forest-cel";
    b.seed = 7;
    const std::uint64_t expected_hash = spec_hash64("icons/potion", "red", "forest-cel", 7, "sparkle");
    EXPECT_EQ(pml::asset_hash64(b, "sparkle"), expected_hash);
    const double expected_rand =
        static_cast<double>(expected_hash >> 11) * (1.0 / 9007199254740992.0);
    EXPECT_DOUBLE_EQ(pml::asset_rand_for(b, "sparkle"), expected_rand);
    EXPECT_EQ(pml::asset_rand_int_for(b, "sparkle", 100), static_cast<std::int64_t>(expected_hash % 100));

    // Bound via the runtime and accessed through builtins.
    load_reference_packs();
    auto bound = pml::begin_asset_binding("icons/potion", "red", 7, "forest-cel");
    ASSERT_TRUE(bound.has_value()) << bound.error().message;
    const auto& active = pml::current_asset_binding();
    EXPECT_TRUE(active.active);
    EXPECT_EQ(active.display_id(), "icons/potion__red");
    EXPECT_EQ(pml::asset_hash64(active, "sparkle"), expected_hash);

    auto id = rt.execute("(asset-id)");
    ASSERT_TRUE(id.success);
    EXPECT_EQ(id.value.get<std::string>(), "icons/potion__red");

    auto seed = rt.execute("(asset-seed)");
    ASSERT_TRUE(seed.success);
    EXPECT_EQ(seed.value.get<int64_t>(), 7);

    auto rnd = rt.execute("(asset-rand \"sparkle\")");
    ASSERT_TRUE(rnd.success) << (rnd.error ? rnd.error->dump() : "");
    EXPECT_DOUBLE_EQ(rnd.value.get<double>(), expected_rand);

    auto rnd_int = rt.execute("(asset-rand-int \"sparkle\" 100)");
    ASSERT_TRUE(rnd_int.success);
    EXPECT_EQ(rnd_int.value.get<int64_t>(), static_cast<std::int64_t>(expected_hash % 100));

    auto range = rt.execute("(list (asset-rand \"a\") (asset-rand \"b\") (asset-rand-int \"a\" 1))");
    ASSERT_TRUE(range.success);
    EXPECT_GE(range.value[0].get<double>(), 0.0);
    EXPECT_LT(range.value[0].get<double>(), 1.0);
    EXPECT_EQ(range.value[2].get<int64_t>(), 0);
}

TEST_F(StylePackTest, AssetRandIsStatelessAndKeyed) {
    load_reference_packs();
    ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "red", 3, "forest-cel").has_value());

    // Evaluation order must not matter (stateless salted hash, not a stream).
    auto forward = rt.execute(
        "(define a (asset-rand \"alpha\")) (define b (asset-rand \"beta\")) "
        "(define c (asset-rand-int \"gamma\" 97)) (list a b c)");
    ASSERT_TRUE(forward.success);
    pml::PMLRuntime rt2;
    {
        pml::PMLContextScope scope2(rt2.context());
        ASSERT_TRUE(pml::StyleRegistry::instance().load_style_pack_file(kForestPath).has_value());
        ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "red", 3, "forest-cel").has_value());
        auto backward = rt2.execute(
            "(define c (asset-rand-int \"gamma\" 97)) (define b (asset-rand \"beta\")) "
            "(define a (asset-rand \"alpha\")) (list a b c)");
        ASSERT_TRUE(backward.success);
        EXPECT_EQ(forward.value, backward.value);

        // Fresh runtime with identical inputs reproduces identical values.
        auto repeat = rt2.execute(
            "(define a (asset-rand \"alpha\")) (define b (asset-rand \"beta\")) "
            "(define c (asset-rand-int \"gamma\" 97)) (list a b c)");
        ASSERT_TRUE(repeat.success);
        EXPECT_EQ(forward.value, repeat.value);
    }

    const double base = pml::asset_rand_for(pml::current_asset_binding(), "alpha");
    // Changing seed, variant, asset or style changes the derived stream.
    ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "red", 4, "forest-cel").has_value());
    EXPECT_NE(pml::asset_rand_for(pml::current_asset_binding(), "alpha"), base);
    ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "blue", 3, "forest-cel").has_value());
    EXPECT_NE(pml::asset_rand_for(pml::current_asset_binding(), "alpha"), base);
    ASSERT_TRUE(pml::begin_asset_binding("icons/sword", "red", 3, "forest-cel").has_value());
    EXPECT_NE(pml::asset_rand_for(pml::current_asset_binding(), "alpha"), base);
    ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "red", 3, "dungeon-pixel").has_value());
    EXPECT_NE(pml::asset_rand_for(pml::current_asset_binding(), "alpha"), base);

    // Different salt gives a different value.
    ASSERT_TRUE(pml::begin_asset_binding("icons/potion", "red", 3, "forest-cel").has_value());
    EXPECT_NE(pml::asset_rand_for(pml::current_asset_binding(), "beta"), base);

    // Binding can be cleared; defaults remain deterministic (empty ids, style "", seed 1).
    pml::end_asset_binding();
    EXPECT_FALSE(pml::current_asset_binding().active);
    EXPECT_EQ(pml::current_asset_binding().seed, 1);
    const auto cleared_hash = spec_hash64("", "", "", 1, "x");
    EXPECT_EQ(pml::asset_hash64(pml::current_asset_binding(), "x"), cleared_hash);
}

TEST_F(StylePackTest, AssetRandIntValidation) {
    auto zero = rt.execute("(asset-rand-int \"a\" 0)");
    ASSERT_FALSE(zero.success);
    EXPECT_NE((*zero.error)["message"].get<std::string>().find("n must be > 0"), std::string::npos);

    auto negative = rt.execute("(asset-rand-int \"a\" -5)");
    ASSERT_FALSE(negative.success);

    auto non_int = rt.execute("(asset-rand-int \"a\" 2.5)");
    ASSERT_FALSE(non_int.success);

    auto non_string = rt.execute("(asset-rand-int 7 10)");
    ASSERT_FALSE(non_string.success);

    auto bad_arity = rt.execute("(asset-rand \"a\" 1)");
    ASSERT_FALSE(bad_arity.success);
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Binding with overrides, load-style-pack / use-style-pack helpers, legacy projection
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST_F(StylePackTest, BindingAppliesOverridesAndProjectsToLegacyRegistries) {
    ASSERT_TRUE(reg().define_style_pack(parse(R"({
        "schema": "pml.style/1", "name": "proj-test", "extends": "cel",
        "palette": {
            "outline": "#101010",
            "roles": {"primary": "#3366aa", "danger": "#cc3333"},
            "ramps": {"shade": ["#111111", "#222222", "#333333"]}
        },
        "shape": {"outlineWidth": 4, "cornerRadius": 6, "pixelGrid": 1, "antiAlias": true},
        "constraints": {"lock": ["palette"]}
    })")).has_value());

    auto bound = pml::begin_asset_binding("icons/test", "", 2, "proj-test",
                                          json{{"shape.outlineWidth", 6}});
    ASSERT_TRUE(bound.has_value()) << bound.error().message;

    // style-token sees the override.
    auto ow = rt.execute("(style-token \"shape.outlineWidth\")");
    ASSERT_TRUE(ow.success) << (ow.error ? ow.error->dump() : "");
    EXPECT_DOUBLE_EQ(ow.value.get<double>(), 6.0);

    // Locked override fails binding and leaves binding untouched.
    auto locked = pml::begin_asset_binding("icons/test", "", 2, "proj-test",
                                           json{{"palette.roles.primary", "#000000"}});
    ASSERT_FALSE(locked.has_value());
    EXPECT_NE(locked.error().message.find("style.override.locked"), std::string::npos);
    EXPECT_EQ(pml::current_asset_binding().asset_id, "icons/test");
    EXPECT_EQ(pml::current_asset_binding().seed, 2);

    // Legacy StyleDescriptor projection reflects the effective (overridden) style.
    auto desc = reg().get("proj-test");
    EXPECT_FLOAT_EQ(desc.outline_width, 6.0f);
    EXPECT_EQ(desc.outline_color, "#101010");
    EXPECT_EQ(desc.shading, "cel");
    EXPECT_TRUE(desc.highlight);
    EXPECT_TRUE(desc.anti_alias);
    EXPECT_EQ(desc.pixel_size, 1);
    EXPECT_FLOAT_EQ(desc.corner_radius, 6.0f);
    EXPECT_EQ(desc.outline_style, "solid");

    // Legacy palette projection is active for legacy components / palette-ref.
    auto active = pml::PaletteManager::instance().active();
    ASSERT_TRUE(active != nullptr);
    EXPECT_EQ(active->get("primary"), "#3366aa");
    EXPECT_EQ(active->get("outline"), "#101010");
    EXPECT_EQ(active->get("shade.0"), "#111111");
    EXPECT_EQ(active->get("shade.2"), "#333333");
    auto pref = rt.execute("(palette-ref \"danger\")");
    ASSERT_TRUE(pref.success);
    EXPECT_EQ(pref.value.get<std::string>(), "#cc3333");

    // (use-style ...) also resolves packs through the legacy registry.
    auto use_ret = rt.execute("(use-style \"proj-test\")");
    ASSERT_TRUE(use_ret.success) << (use_ret.error ? use_ret.error->dump() : "");
}

TEST_F(StylePackTest, LegacyStylesAndDefineStyleStillWork) {
    // Built-in presets are untouched.
    auto cel = reg().get("cel");
    EXPECT_FLOAT_EQ(cel.outline_width, 2.5f);
    EXPECT_EQ(cel.shading, "cel");
    auto pixel = reg().get("pixel");
    EXPECT_EQ(pixel.pixel_size, 2);
    EXPECT_EQ(pixel.shading, "pixel");
    auto flat = reg().get("flat");
    EXPECT_FLOAT_EQ(flat.outline_width, 0.0f);
    EXPECT_EQ(flat.shading, "flat");

    // Unknown names still fall back to cel.
    auto fallback = reg().get("definitely-unknown-style");
    EXPECT_FLOAT_EQ(fallback.outline_width, 2.5f);

    // define-style keeps working and overrides a projection of the same name.
    load_reference_packs();
    EXPECT_TRUE(reg().has("forest-cel"));
    auto projected = reg().get("forest-cel");
    EXPECT_FLOAT_EQ(projected.outline_width, 2.0f);
    EXPECT_EQ(projected.outline_color, "#1a2230");
    EXPECT_EQ(projected.shading, "cel");
    EXPECT_TRUE(projected.anti_alias);
    EXPECT_FLOAT_EQ(projected.corner_radius, 3.0f);

    auto ds = rt.execute("(define-style \"forest-cel\" :outline-width 9 :outline-color \"#000000\")");
    ASSERT_TRUE(ds.success) << (ds.error ? ds.error->dump() : "");
    auto overridden = reg().get("forest-cel");
    EXPECT_FLOAT_EQ(overridden.outline_width, 9.0f);
    EXPECT_EQ(overridden.outline_color, "#000000");

    // Built-in bases are not affected by packs with different names.
    auto cel_after = reg().get("cel");
    EXPECT_FLOAT_EQ(cel_after.outline_width, 2.5f);

    // Legacy define-palette / palette-ref still function.
    auto dp = rt.execute("(define-palette \"legacy-p\" (list (list \"ink\" \"#010203\"))) "
                         "(palette-ref \"ink\")");
    ASSERT_TRUE(dp.success) << (dp.error ? dp.error->dump() : "");
    (void)dp;
}

TEST_F(StylePackTest, LoadAndUseStylePackBuiltins) {
    auto loaded = rt.execute("(load-style-pack \"examples/agent-pack/styles/forest-cel.style.json\")");
    ASSERT_TRUE(loaded.success) << (loaded.error ? loaded.error->dump() : "");
    EXPECT_EQ(loaded.value.get<std::string>(), "forest-cel");
    EXPECT_TRUE(reg().has_style_pack("forest-cel"));

    auto used = rt.execute("(use-style-pack \"forest-cel\")");
    ASSERT_TRUE(used.success) << (used.error ? used.error->dump() : "");

    auto name = rt.execute("(style-name)");
    ASSERT_TRUE(name.success);
    EXPECT_EQ(name.value.get<std::string>(), "forest-cel");

    auto color = rt.execute("(palette-role \"primary\")");
    ASSERT_TRUE(color.success);
    EXPECT_EQ(color.value.get<std::string>(), "#4f9d69");

    auto bad = rt.execute("(load-style-pack \"no/such/file.style.json\")");
    ASSERT_FALSE(bad.success);
    EXPECT_NE((*bad.error)["message"].get<std::string>().find("cannot read style pack"), std::string::npos);
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Style lint
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace {

pml::Result<pml::StylePack> resolve_inline(const pml::PMLRuntime& /*rt*/, const json& pack) {
    auto& registry = pml::StyleRegistry::instance();
    auto name = registry.define_style_pack(pack, "inline-test");
    if (!name.has_value())
        return std::unexpected(name.error());
    return registry.resolve_style_pack(*name);
}

} // namespace

TEST_F(StylePackTest, LintImagePalettePassesAndFlagsOffPalette) {
    auto style = resolve_inline(rt, parse(R"({
        "schema": "pml.style/1", "name": "lint-palette",
        "palette": {"outline": "#000000", "roles": {"primary": "#112233", "danger": "#aa0000"}},
        "shape": {"antiAlias": true},
        "constraints": {"paletteOnly": true}
    })"));
    ASSERT_TRUE(style.has_value()) << style.error().message;

    auto pixel = [](std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
        return std::vector<std::uint8_t>{r, g, b, a};
    };

    // 2x2 image: palette colors + transparent background -> clean.
    std::vector<std::uint8_t> clean;
    for (auto p : {pixel(0x11, 0x22, 0x33, 255), pixel(0xaa, 0x00, 0x00, 255),
                   pixel(0x00, 0x00, 0x00, 255), pixel(0, 0, 0, 0)}) {
        clean.insert(clean.end(), p.begin(), p.end());
    }
    auto issues = pml::lint_image_pixels(*style, clean.data(), 2, 2);
    EXPECT_TRUE(issues.empty());

    // Add an opaque off-palette pixel.
    std::vector<std::uint8_t> off = clean;
    auto bad = pixel(0x12, 0x34, 0x56, 255);
    std::copy(bad.begin(), bad.end(), off.begin() + 0); // overwrite pixel 0
    issues = pml::lint_image_pixels(*style, off.data(), 2, 2);
    ASSERT_EQ(issues.size(), 1u);
    EXPECT_EQ(issues[0].severity, "error");
    EXPECT_EQ(issues[0].code, "style.check.palette");
    EXPECT_EQ(issues[0].rule, "paletteOnly");
    EXPECT_EQ(issues[0].color, "#123456");
    EXPECT_EQ(issues[0].count, 1);
    EXPECT_FALSE(issues[0].hint.empty());

    // Semi-transparent off-palette pixel with antiAlias on -> warning (AA bleed).
    std::vector<std::uint8_t> bleed = clean;
    auto blend = pixel(0x12, 0x34, 0x56, 128);
    std::copy(blend.begin(), blend.end(), bleed.begin() + 4);
    issues = pml::lint_image_pixels(*style, bleed.data(), 2, 2);
    ASSERT_EQ(issues.size(), 1u);
    EXPECT_EQ(issues[0].severity, "warning");
    EXPECT_EQ(issues[0].code, "style.check.palette");

    // Low-alpha pixels are ignored.
    std::vector<std::uint8_t> faint = clean;
    auto low = pixel(0x12, 0x34, 0x56, 4);
    std::copy(low.begin(), low.end(), faint.begin() + 4);
    EXPECT_TRUE(pml::lint_image_pixels(*style, faint.data(), 2, 2).empty());
}

TEST_F(StylePackTest, LintImageSeverityAndMaxColors) {
    auto strict = resolve_inline(rt, parse(R"({
        "schema": "pml.style/1", "name": "lint-strict",
        "palette": {"roles": {"primary": "#112233"}},
        "shape": {"antiAlias": false},
        "constraints": {"paletteOnly": true}
    })"));
    ASSERT_TRUE(strict.has_value()) << strict.error().message;

    auto px = [](std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
        return std::vector<std::uint8_t>{r, g, b, a};
    };
    // antiAlias off: semi-transparent off-palette pixel is an error.
    std::vector<std::uint8_t> img;
    for (auto p : {px(0x11, 0x22, 0x33, 255), px(0x12, 0x34, 0x56, 128)}) {
        img.insert(img.end(), p.begin(), p.end());
    }
    auto issues = pml::lint_image_pixels(*strict, img.data(), 2, 1);
    ASSERT_EQ(issues.size(), 1u);
    EXPECT_EQ(issues[0].severity, "error");

    // paletteOnly off -> palette violations are not reported.
    auto unconstrained = resolve_inline(rt, parse(R"({
        "schema": "pml.style/1", "name": "lint-free",
        "palette": {"roles": {"primary": "#112233"}},
        "constraints": {"paletteOnly": false}
    })"));
    ASSERT_TRUE(unconstrained.has_value());
    issues = pml::lint_image_pixels(*unconstrained, img.data(), 2, 1);
    EXPECT_TRUE(issues.empty());

    // maxColors violation counts distinct fully-opaque colors.
    auto limited = resolve_inline(rt, parse(R"({
        "schema": "pml.style/1", "name": "lint-colors",
        "palette": {"roles": {"a": "#112233", "b": "#445566", "c": "#778899"}},
        "constraints": {"paletteOnly": true, "maxColors": 2}
    })"));
    ASSERT_TRUE(limited.has_value());
    std::vector<std::uint8_t> three;
    for (auto p : {px(0x11, 0x22, 0x33, 255), px(0x44, 0x55, 0x66, 255),
                   px(0x77, 0x88, 0x99, 255), px(0x77, 0x88, 0x99, 128)}) {
        three.insert(three.end(), p.begin(), p.end());
    }
    issues = pml::lint_image_pixels(*limited, three.data(), 2, 2);
    ASSERT_EQ(issues.size(), 1u);
    EXPECT_EQ(issues[0].severity, "error");
    EXPECT_EQ(issues[0].code, "style.check.max-colors");
    EXPECT_EQ(issues[0].rule, "maxColors");
    EXPECT_EQ(issues[0].count, 3);
}

TEST_F(StylePackTest, LintSourceFlagsHardcodedColorsAndIgnoresComments) {
    auto style = resolve_inline(rt, parse(R"({
        "schema": "pml.style/1", "name": "lint-src",
        "palette": {"roles": {"primary": "#112233"}}
    })"));
    ASSERT_TRUE(style.has_value()) << style.error().message;

    const std::string source =
        "; comment color \"#123456\"\n"
        "(circle 1 1 2 :fill \"#ff0000\")\n"
        "(list \"#abc\" #t #f \"not-a-color\" \"#12345\" \"#ff0000ff\")\n"
        "(rect 0 0 4 4 :fill \"#ggg\")\n"
        "(add obj #00ff00aa)\n";
    auto issues = pml::lint_source_colors(source, *style, "sample.pml");
    ASSERT_EQ(issues.size(), 4u) << (issues.empty() ? "" : issues[0].message);
    for (const auto& issue : issues) {
        EXPECT_EQ(issue.severity, "warning");
        EXPECT_EQ(issue.code, "style.check.hardcoded-color");
        EXPECT_EQ(issue.rule, "hardcoded-color");
        EXPECT_FALSE(issue.hint.empty());
        EXPECT_GT(issue.line, 0);
        EXPECT_GT(issue.column, 0);
    }
    EXPECT_EQ(issues[0].line, 2);
    EXPECT_EQ(issues[0].color, "#ff0000");
    EXPECT_NE(issues[0].message.find("sample.pml:2:"), std::string::npos);
    EXPECT_EQ(issues[1].line, 3);
    EXPECT_EQ(issues[1].color, "#aabbcc"); // #abc canonicalized
    EXPECT_EQ(issues[2].line, 3);
    EXPECT_EQ(issues[2].color, "#ff0000");
    EXPECT_EQ(issues[3].line, 5);
    EXPECT_EQ(issues[3].color, "#00ff00"); // 8-digit literal -> RGB part
}

// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Token propagation through a rendered template (requires the Skia backend)
// --------------------------------------------------------------------------------------------------------------------------------------------------------------------------

#ifdef PML_USE_SKIA
namespace {

std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

} // namespace

TEST_F(StylePackTest, TokenChangePropagatesThroughTemplateRender) {
    const auto tmp_root = std::filesystem::temp_directory_path() / "pml_style_token_render_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp_root, ec);
    std::filesystem::create_directories(tmp_root, ec);

    load_reference_packs();
    const std::string script = R"(
(set-backend! "skia")
(canvas 32 32)
(define ow (->double (style-token "shape.outlineWidth")))
(add (circle 16 16 (+ 4.0 (* ow 2.0)) :fill (palette-role "primary") :stroke (style-token "palette.outline") :stroke-width ow))
(add (circle (+ 8.0 (asset-rand-int "spark-x" 8)) (+ 8.0 (asset-rand-int "spark-y" 8)) 2.0 :fill (palette-role "accent")))
(render "icon.png")
)";

    auto render_to = [&](const std::string& subdir, const json& overrides) -> std::vector<std::uint8_t> {
        pml::PMLRuntime runtime;
        const auto out_dir = tmp_root / subdir;
        std::filesystem::create_directories(out_dir, ec);
        {
            pml::PMLContextScope ctx_scope(runtime.context());
            EXPECT_TRUE(pml::StyleRegistry::instance().load_style_pack_file(kForestPath).has_value());
            auto bound = pml::begin_asset_binding("icons/potion", "red", 1, "forest-cel", overrides);
            EXPECT_TRUE(bound.has_value()) << bound.error().message;
            runtime.context().output_dir = out_dir.string();
            auto r = runtime.execute(script, "<style-render-test>");
            EXPECT_TRUE(r.success) << (r.error ? r.error->dump() : "");
            pml::end_asset_binding();
        }
        return read_file_bytes(out_dir / "icon.png");
    };

    const auto baseline_a = render_to("a", json::object());
    const auto baseline_b = render_to("b", json::object());
    const auto retuned = render_to("c", json{{"shape.outlineWidth", 6}});

    ASSERT_FALSE(baseline_a.empty());
    // Same style + seed + params produces byte-identical output.
    EXPECT_EQ(baseline_a, baseline_b);
    // Changing a style token (outlineWidth 2 -> 6) visibly restyles the template.
    EXPECT_NE(baseline_a, retuned);

    // Changing the override changes only style-derived output deterministically.
    const auto retuned_again = render_to("d", json{{"shape.outlineWidth", 6}});
    EXPECT_EQ(retuned, retuned_again);

    std::filesystem::remove_all(tmp_root, ec);
}
#endif // PML_USE_SKIA