// ==========================================================================================================================================================================================================================================═
// Editor protocol / scene JSON tests — pml.editor/1 envelope, scene tree, diagnostics
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/api/api.h"
#include "pml/api/editor_protocol.h"
#include "pml/core/version.h"

#include <nlohmann/json.hpp>

#include <string>

namespace pml {
namespace {

nlohmann::json run_document(const std::string& source,
                            const std::string& filename,
                            bool include_scene = true) {
    PMLRuntime rt;
    nlohmann::json options = {{"filename", filename}, {"include_scene", include_scene}};
    return rt.execute_document(source, options);
}

}  // namespace

TEST(EditorProtocol, DocumentEnvelopeAndRectNode) {
    const std::string line1 = "(canvas 120 90 :bg \"#ffffff\")";
    const std::string line2 =
        "(add (rect 10 20 30 40 :fill \"#ff0000\" :stroke \"#000000\" "
        ":stroke-width 2 :opacity 0.5 :blend-mode \"multiply\"))";
    auto doc = run_document(line1 + "\n" + line2, "scene_test.pml");

    EXPECT_EQ(doc["protocol"], kEditorProtocol);
    EXPECT_EQ(doc["pml_version"], kVersion);
    ASSERT_TRUE(doc["success"].get<bool>());
    EXPECT_TRUE(doc["error"].is_null());
    ASSERT_TRUE(doc["diagnostics"].is_array());
    EXPECT_TRUE(doc["diagnostics"].empty());
    ASSERT_TRUE(doc["timeline"].is_object());

    ASSERT_TRUE(doc["scene"].is_object());
    const auto& scene = doc["scene"];
    EXPECT_EQ(scene["kind"], "canvas");
    EXPECT_EQ(scene["width"], 120);
    EXPECT_EQ(scene["height"], 90);
    EXPECT_EQ(scene["background"], "#ffffff");
    ASSERT_EQ(scene["nodes"].size(), 1u);

    const auto& node = scene["nodes"][0];
    EXPECT_EQ(node["path"], "0");
    EXPECT_FALSE(node.value("id", "").empty());
    EXPECT_EQ(node["shape"], "rect");
    EXPECT_EQ(node["fill"], "#ff0000");
    EXPECT_EQ(node["stroke"], "#000000");
    EXPECT_DOUBLE_EQ(node["stroke_width"].get<double>(), 2.0);
    EXPECT_DOUBLE_EQ(node["opacity"].get<double>(), 0.5);
    EXPECT_EQ(node["blend_mode"], "multiply");
    ASSERT_TRUE(node["transform"].is_array());
    EXPECT_EQ(node["transform"].size(), 6u);
    EXPECT_DOUBLE_EQ(node["params"]["x"].get<double>(), 10.0);
    EXPECT_DOUBLE_EQ(node["params"]["w"].get<double>(), 30.0);
    EXPECT_TRUE(node["fill_gradient"].is_null());
    ASSERT_TRUE(node["children"].is_array());
    EXPECT_TRUE(node["children"].empty());

    const auto& source = node["source"];
    ASSERT_TRUE(source.is_object());
    EXPECT_EQ(source["file"], "scene_test.pml");
    EXPECT_EQ(source["start"]["line"], 2);
    EXPECT_EQ(source["start"]["column"], 6);
    EXPECT_EQ(source["end"]["line"], 2);
    EXPECT_EQ(source["end"]["column"], static_cast<int>(line2.size()));
}

TEST(EditorProtocol, GroupChildrenPathsAndSources) {
    const std::string line1 = "(canvas 100 100)";
    const std::string line2 =
        "(add (group (circle 10 10 5 :fill \"red\") (rect 0 0 5 5 :fill \"blue\")))";
    auto doc = run_document(line1 + "\n" + line2, "group_json.pml");
    ASSERT_TRUE(doc["success"].get<bool>());

    const auto& nodes = doc["scene"]["nodes"];
    ASSERT_EQ(nodes.size(), 1u);
    const auto& group = nodes[0];
    EXPECT_EQ(group["path"], "0");
    EXPECT_EQ(group["shape"], "group");
    ASSERT_EQ(group["children"].size(), 2u);

    const auto& c0 = group["children"][0];
    const auto& c1 = group["children"][1];
    EXPECT_EQ(c0["path"], "0/0");
    EXPECT_EQ(c0["shape"], "circle");
    EXPECT_EQ(c1["path"], "0/1");
    EXPECT_EQ(c1["shape"], "rect");

    const int group_start = static_cast<int>(line2.find("(group")) + 1;
    const int circle_start = static_cast<int>(line2.find("(circle")) + 1;
    const int rect_start = static_cast<int>(line2.find("(rect")) + 1;
    EXPECT_EQ(group["source"]["start"]["column"], group_start);
    EXPECT_EQ(c0["source"]["start"]["column"], circle_start);
    EXPECT_EQ(c1["source"]["start"]["column"], rect_start);
    EXPECT_EQ(c0["source"]["file"], "group_json.pml");
    EXPECT_EQ(c1["source"]["file"], "group_json.pml");
}

TEST(EditorProtocol, GradientAndTextParams) {
    const std::string source =
        "(canvas 100 100)\n"
        "(define grad (linear-gradient '((0.0 \"#ff0000\") (1.0 \"#0000ff\")) "
        ":x1 0 :y1 0 :x2 1 :y2 0))\n"
        "(add (rect 0 0 50 50 :fill-gradient grad))\n"
        "(add (text 10 20 \"Hi\" :fill \"#123456\" :font-size 18))";
    auto doc = run_document(source, "gradient.pml");
    ASSERT_TRUE(doc["success"].get<bool>()) << doc["error"].dump();

    const auto& nodes = doc["scene"]["nodes"];
    ASSERT_EQ(nodes.size(), 2u);

    const auto& rect = nodes[0];
    EXPECT_EQ(rect["shape"], "rect");
    EXPECT_TRUE(rect["fill"].is_null());
    ASSERT_TRUE(rect["fill_gradient"].is_object());
    EXPECT_EQ(rect["fill_gradient"]["type"], "linear");
    EXPECT_DOUBLE_EQ(rect["fill_gradient"]["x2"].get<double>(), 1.0);
    ASSERT_EQ(rect["fill_gradient"]["stops"].size(), 2u);
    EXPECT_DOUBLE_EQ(rect["fill_gradient"]["stops"][0]["position"].get<double>(), 0.0);
    EXPECT_EQ(rect["fill_gradient"]["stops"][0]["color"], "#ff0000");
    EXPECT_EQ(rect["fill_gradient"]["stops"][1]["color"], "#0000ff");

    const auto& text = nodes[1];
    EXPECT_EQ(text["shape"], "text");
    EXPECT_EQ(text["fill"], "#123456");
    EXPECT_EQ(text["params"]["text"], "Hi");
    EXPECT_DOUBLE_EQ(text["params"]["font-size"].get<double>(), 18.0);
    EXPECT_DOUBLE_EQ(text["params"]["x"].get<double>(), 10.0);
    EXPECT_EQ(text["source"]["start"]["line"], 4);
}

TEST(EditorProtocol, CompositionAndLayerTree) {
    const std::string source =
        "(define comp (make-composition \"cprobe\" 16 16 :bg \"#000000\"))\n"
        "(define bg (make-layer \"bg\" (rect 0 0 16 16 :fill \"#ff0000\")))\n"
        "(set! comp (composition-add comp bg))\n";
    auto doc = run_document(source, "comp.pml");
    ASSERT_TRUE(doc["success"].get<bool>()) << doc["error"].dump();

    ASSERT_TRUE(doc["compositions"].is_array());
    ASSERT_FALSE(doc["compositions"].empty());
    const nlohmann::json* comp_json = nullptr;
    for (const auto& entry : doc["compositions"]) {
        if (entry["layers"].size() == 1u) {
            comp_json = &entry;
        }
    }
    ASSERT_NE(comp_json, nullptr) << doc["compositions"].dump();
    const auto& comp = *comp_json;
    EXPECT_EQ(comp["name"], "cprobe");
    EXPECT_EQ(comp["width"], 16);
    EXPECT_EQ(comp["height"], 16);
    ASSERT_EQ(comp["layers"].size(), 1u);

    const auto& layer = comp["layers"][0];
    EXPECT_EQ(layer["path"], "0");
    EXPECT_EQ(layer["kind"], "leaf");
    EXPECT_EQ(layer["name"], "bg");
    EXPECT_TRUE(layer["visible"].get<bool>());
    EXPECT_FALSE(layer["locked"].get<bool>());
    EXPECT_TRUE(layer["mask"].is_null());
    EXPECT_TRUE(layer["children"].is_array());
    EXPECT_TRUE(layer["children"].empty());

    const auto& leaf = layer["leaf"];
    ASSERT_TRUE(leaf.is_object());
    EXPECT_EQ(leaf["path"], "0/leaf");
    EXPECT_EQ(leaf["shape"], "rect");
    EXPECT_EQ(leaf["fill"], "#ff0000");
    EXPECT_EQ(leaf["source"]["file"], "comp.pml");
    EXPECT_EQ(leaf["source"]["start"]["line"], 2);
}

TEST(EditorProtocol, DiagnosticsForParseErrors) {
    auto doc = run_document("(canvas 10 10)\n(add (rect 0 0 10", "bad.pml");

    EXPECT_EQ(doc["protocol"], kEditorProtocol);
    EXPECT_FALSE(doc["success"].get<bool>());
    EXPECT_TRUE(doc["scene"].is_null());
    ASSERT_FALSE(doc["diagnostics"].empty());
    const auto& diag = doc["diagnostics"][0];
    EXPECT_EQ(diag["severity"], "error");
    EXPECT_TRUE(diag.contains("type"));
    EXPECT_TRUE(diag.contains("message"));
    EXPECT_EQ(diag["filename"], "bad.pml");
    EXPECT_GE(diag.value("line", 0), 1);
}

TEST(EditorProtocol, DiagnosticsForEvaluationErrors) {
    auto doc = run_document("(canvas 10 10)\n(add (rect 1 2 (+ 1 \"x\") 4))", "eval.pml");
    EXPECT_FALSE(doc["success"].get<bool>());
    ASSERT_FALSE(doc["diagnostics"].empty());
    const auto& diag = doc["diagnostics"][0];
    EXPECT_EQ(diag["severity"], "error");
    EXPECT_EQ(diag["type"], "PMLTypeError");
    EXPECT_TRUE(diag.contains("message"));
    EXPECT_TRUE(doc["scene"].is_null());
}

TEST(EditorProtocol, IncludeSceneFalseOmitsScene) {
    auto doc = run_document("(canvas 20 20)\n(add (rect 0 0 5 5 :fill \"red\"))",
                            "noscene.pml", false);
    ASSERT_TRUE(doc["success"].get<bool>());
    EXPECT_TRUE(doc["scene"].is_null());
    EXPECT_TRUE(doc["compositions"].is_array());
    EXPECT_TRUE(doc["timeline"].is_object());
}

TEST(EditorProtocol, DiagnosticsExpandAggregateDetails) {
    nlohmann::json aggregate = {
        {"type", "PMLSyntaxError"},
        {"message", "2 parse errors encountered"},
        {"details", nlohmann::json::array({
            {{"type", "PMLSyntaxError"}, {"message", "first"}, {"line", 1}},
            {{"type", "PMLSyntaxError"}, {"message", "second"}, {"line", 3}},
        })},
    };
    auto diagnostics = diagnostics_from_error_json(aggregate);
    ASSERT_EQ(diagnostics.size(), 2u);
    EXPECT_EQ(diagnostics[0]["severity"], "error");
    EXPECT_EQ(diagnostics[0]["message"], "first");
    EXPECT_EQ(diagnostics[0]["line"], 1);
    EXPECT_EQ(diagnostics[1]["severity"], "error");
    EXPECT_EQ(diagnostics[1]["message"], "second");
    EXPECT_EQ(diagnostics[1]["line"], 3);
    EXPECT_TRUE(diagnostics_from_error_json(nullptr).empty());
}

TEST(EditorProtocol, ValueSerializationTagsNonJsonTypes) {
    Value list = make_list_value({
        Value(1),
        Value(Symbol("foo")),
        Value(Keyword("mode")),
        Value(std::string("x")),
    });
    auto j = value_to_editor_json(list);
    ASSERT_TRUE(j.is_array());
    ASSERT_EQ(j.size(), 4u);
    EXPECT_EQ(j[0], 1);
    EXPECT_EQ(j[1]["$type"], "symbol");
    EXPECT_EQ(j[1]["value"], "foo");
    EXPECT_EQ(j[2]["$type"], "keyword");
    EXPECT_EQ(j[2]["value"], "mode");
    EXPECT_EQ(j[3], "x");

    // execute_document keeps the legacy RenderResult value serialization.
    auto doc = run_document("'(1 :mode \"x\")", "value.pml");
    ASSERT_TRUE(doc["success"].get<bool>());
    ASSERT_EQ(doc["value"].size(), 3u);
    EXPECT_EQ(doc["value"][0], 1);
    EXPECT_EQ(doc["value"][1], "<keyword:mode>");
    EXPECT_EQ(doc["value"][2], "x");
}

}  // namespace pml
