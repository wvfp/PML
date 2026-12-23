// ==========================================================================================================================================================================================================================================═
// MCP server tests — framing robustness, JSON-RPC dispatch and render_sprite metadata
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/core/version.h"
#include "pml/mcp/mcp_server.h"

#include <nlohmann/json.hpp>

#include <set>
#include <sstream>
#include <string>

namespace {

nlohmann::json rpc_request(const std::string& method,
                           nlohmann::json params = nlohmann::json::object(),
                           int id = 1)
{
    nlohmann::json req;
    req["jsonrpc"] = "2.0";
    req["id"] = id;
    req["method"] = method;
    req["params"] = std::move(params);
    return req;
}

std::string frame(const std::string& body)
{
    return "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}

}  // namespace

TEST(MCPFraming, ReadsValidFrameCaseInsensitiveHeader) {
    std::istringstream in("content-type: application/json\r\n"
                          "content-length: 5 \r\n\r\nhello");
    std::string body;
    EXPECT_TRUE(pml::MCPServer::read_framed_message(in, body));
    EXPECT_EQ(body, "hello");
}

TEST(MCPFraming, RejectsMalformedContentLength) {
    for (const std::string& bad : {"abc", "-5", "12x", "999999999999999999999999999999"}) {
        std::istringstream in("Content-Length: " + bad + "\r\n\r\n{}");
        std::string body = "unchanged";
        EXPECT_FALSE(pml::MCPServer::read_framed_message(in, body)) << bad;
        EXPECT_TRUE(body.empty()) << bad;
    }
}

TEST(MCPFraming, RejectsMissingHeaderAndShortBody) {
    {
        std::istringstream in("Content-Type: application/json\r\n\r\n{}");
        std::string body;
        EXPECT_FALSE(pml::MCPServer::read_framed_message(in, body));
    }
    {
        std::istringstream in("Content-Length: 10\r\n\r\nabc");
        std::string body;
        EXPECT_FALSE(pml::MCPServer::read_framed_message(in, body));
    }
}

TEST(MCPDispatch, InitializeReportsUnifiedVersion) {
    pml::MCPServer server;
    auto resp = nlohmann::json::parse(
        server.handle_message(rpc_request("initialize").dump()));
    EXPECT_EQ(resp["result"]["serverInfo"]["version"], pml::kVersion);
    EXPECT_EQ(std::string(pml::kVersion), "0.3.0");
}

TEST(MCPDispatch, ParseErrorAndNotificationHandling) {
    pml::MCPServer server;
    auto parse_err = nlohmann::json::parse(server.handle_message("{not json"));
    EXPECT_EQ(parse_err["error"]["code"], -32700);

    nlohmann::json notification = rpc_request("notifications/initialized");
    notification.erase("id");
    EXPECT_EQ(server.handle_message(notification.dump()), std::string());
}

TEST(MCPDispatch, RequiresInitializationBeforeTools) {
    pml::MCPServer server;
    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/list").dump()));
    EXPECT_EQ(resp["error"]["code"], -32000);

    server.handle_message(rpc_request("initialize").dump());
    auto list = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/list").dump()));
    EXPECT_EQ(list["result"]["tools"].size(), 15u);
    bool has_inspect = false;
    bool has_contact_sheet = false;
    std::set<std::string> names;
    for (const auto& tool : list["result"]["tools"]) {
        const std::string name = tool.value("name", "");
        names.insert(name);
        if (name == "inspect_pml") {
            has_inspect = true;
        }
        if (name == "get_contact_sheet") {
            has_contact_sheet = true;
        }
    }
    EXPECT_TRUE(has_inspect);
    EXPECT_TRUE(has_contact_sheet);
    for (const char* required : {"list_styles", "describe_style", "list_templates",
                                 "describe_template", "inspect_asset"}) {
        EXPECT_TRUE(names.count(required) == 1) << "missing tool: " << required;
    }
}

TEST(MCPTools, RenderSpriteReportsCanvasDimensions) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json params;
    params["name"] = "render_sprite";
    params["arguments"]["source"] = "(sprite-canvas 32 48 :bg \"transparent\")";

    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", params).dump()));
    ASSERT_TRUE(resp.contains("result"));
    const std::string text = resp["result"]["content"][0]["text"].get<std::string>();
    auto sprite = nlohmann::json::parse(text);
    EXPECT_TRUE(sprite["success"].get<bool>());
    EXPECT_EQ(sprite["width"].get<int>(), 32);
    EXPECT_EQ(sprite["height"].get<int>(), 48);
    EXPECT_EQ(sprite["format"].get<std::string>(), "PNG");
}

TEST(MCPTools, ValidateReportsSyntaxErrors) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json params;
    params["name"] = "validate";
    params["arguments"]["source"] = "(+ 1";

    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", params).dump()));
    ASSERT_TRUE(resp.contains("result"));
    const std::string text = resp["result"]["content"][0]["text"].get<std::string>();
    auto validation = nlohmann::json::parse(text);
    EXPECT_FALSE(validation["valid"].get<bool>());
    EXPECT_FALSE(validation["errors"].empty());
}

TEST(MCPTools, ValidateProjectRenderedRunsQualityRules) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json params;
    params["name"] = "validate_project";
    params["arguments"]["manifest"] = "examples/agent-pack/pml.project.json";
    params["arguments"]["render"] = true;
    params["arguments"]["golden"] = "off";
    // Render-mode validation defaults to the compact summary; the full
    // pml.assets/1 report is opt-in via details.
    params["arguments"]["details"] = true;
    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", params).dump()));
    ASSERT_TRUE(resp.contains("result"));
    auto report = nlohmann::json::parse(
        resp["result"]["content"][0]["text"].get<std::string>());
    EXPECT_EQ(report["schema"], "pml.assets/1");
    EXPECT_TRUE(report["success"].get<bool>()) << report.dump(2);
    EXPECT_FALSE(report["published"].get<bool>()) << "rendered validation must not publish";
    ASSERT_EQ(report["assets"].size(), 41u);

    bool has_rule_diag = false;
    for (const auto& d : report["diagnostics"]) {
        if (d.value("rule", "") == "style.check.palette" || d.value("code", "") == "style.check.palette") {
            has_rule_diag = true;
        }
    }
    EXPECT_TRUE(has_rule_diag) << "expected pixel style diagnostics from the rendered run";
}

TEST(MCPTools, ProjectToolsValidateAndDescribeReferencePack) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json validate_params;
    validate_params["name"] = "validate_project";
    validate_params["arguments"]["manifest"] = "examples/agent-pack/pml.project.json";
    auto validate_resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", validate_params).dump()));
    ASSERT_TRUE(validate_resp.contains("result"));
    auto validation = nlohmann::json::parse(
        validate_resp["result"]["content"][0]["text"].get<std::string>());
    EXPECT_EQ(validation["schema"], "pml.validate/1");
    EXPECT_TRUE(validation["success"].get<bool>());
    EXPECT_EQ(validation["assetCount"].get<int>(), 41);

    nlohmann::json describe_params;
    describe_params["name"] = "describe_project";
    describe_params["arguments"]["manifest"] = "examples/agent-pack/pml.project.json";
    auto describe_resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", describe_params).dump()));
    ASSERT_TRUE(describe_resp.contains("result"));
    auto description = nlohmann::json::parse(
        describe_resp["result"]["content"][0]["text"].get<std::string>());
    EXPECT_EQ(description["schema"], "pml.describe/1");
    EXPECT_TRUE(description["success"].get<bool>());
    ASSERT_EQ(description["assets"].size(), 41u);
}

TEST(MCPTools, InspectPmlReturnsEditorProtocolEnvelope) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json params;
    params["name"] = "inspect_pml";
    params["arguments"]["source"] =
        "(canvas 40 30)\n(add (rect 1 2 3 4 :fill \"red\"))";
    params["arguments"]["filename"] = "mcp_inspect.pml";

    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", params).dump()));
    ASSERT_TRUE(resp.contains("result"));
    const std::string text = resp["result"]["content"][0]["text"].get<std::string>();
    auto doc = nlohmann::json::parse(text);
    EXPECT_EQ(doc["protocol"], "pml.editor/1");
    EXPECT_EQ(doc["pml_version"], pml::kVersion);
    EXPECT_TRUE(doc["success"].get<bool>());
    EXPECT_TRUE(doc["diagnostics"].is_array());
    ASSERT_TRUE(doc["scene"].is_object());
    ASSERT_EQ(doc["scene"]["nodes"].size(), 1u);
    const auto& node = doc["scene"]["nodes"][0];
    EXPECT_EQ(node["shape"], "rect");
    EXPECT_EQ(node["source"]["file"], "mcp_inspect.pml");
    EXPECT_EQ(node["source"]["start"]["line"], 2);
}

TEST(MCPTools, InspectPmlReportsMissingSourceAndHonoursIncludeScene) {
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    nlohmann::json missing;
    missing["name"] = "inspect_pml";
    missing["arguments"] = nlohmann::json::object();
    auto missing_resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", missing).dump()));
    ASSERT_TRUE(missing_resp.contains("result"));
    auto missing_doc = nlohmann::json::parse(
        missing_resp["result"]["content"][0]["text"].get<std::string>());
    EXPECT_EQ(missing_doc["protocol"], "pml.editor/1");
    EXPECT_FALSE(missing_doc["success"].get<bool>());
    ASSERT_FALSE(missing_doc["diagnostics"].empty());
    EXPECT_EQ(missing_doc["diagnostics"][0]["type"], "ArgumentError");

    nlohmann::json no_scene;
    no_scene["name"] = "inspect_pml";
    no_scene["arguments"]["source"] = "(canvas 10 10)";
    no_scene["arguments"]["include_scene"] = false;
    auto no_scene_resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", no_scene).dump()));
    auto no_scene_doc = nlohmann::json::parse(
        no_scene_resp["result"]["content"][0]["text"].get<std::string>());
    EXPECT_TRUE(no_scene_doc["success"].get<bool>());
    EXPECT_TRUE(no_scene_doc["scene"].is_null());
}

// ==========================================================================================================================================================================================================================================═
// M5 — agent directory tools and summary/detail layering
// ==========================================================================================================================================================================================================================================═

namespace {

nlohmann::json call_tool(pml::MCPServer& server, const std::string& tool,
                         nlohmann::json args)
{
    nlohmann::json params;
    params["name"] = tool;
    params["arguments"] = std::move(args);
    auto resp = nlohmann::json::parse(server.handle_message(
        rpc_request("tools/call", params).dump()));
    if (!resp.contains("result")) return resp;
    return nlohmann::json::parse(resp["result"]["content"][0]["text"].get<std::string>());
}

constexpr const char* kPackManifest = "examples/agent-pack/pml.project.json";

}  // namespace

TEST(MCPTools, StyleDirectoryListsAndDescribesPacks)
{
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    auto list = call_tool(server, "list_styles", {{"manifest", kPackManifest}});
    EXPECT_EQ(list["schema"], "pml.styles/1");
    EXPECT_TRUE(list["success"].get<bool>()) << list.dump(2);
    ASSERT_TRUE(list["styles"].is_array());
    EXPECT_EQ(list["styles"].size(), 3u);
    bool has_forest = false;
    for (const auto& s : list["styles"]) {
        if (s.value("name", "") == "forest-cel") {
            has_forest = true;
            EXPECT_TRUE(s.contains("constraints"));
            EXPECT_FALSE(s.contains("tokens")) << "list output must stay summary-sized";
        }
    }
    EXPECT_TRUE(has_forest);

    auto detail = call_tool(server, "describe_style",
                            {{"manifest", kPackManifest}, {"name", "forest-cel"}});
    EXPECT_EQ(detail["schema"], "pml.style.describe/1");
    EXPECT_TRUE(detail["success"].get<bool>()) << detail.dump(2);
    EXPECT_EQ(detail["name"], "forest-cel");
    ASSERT_TRUE(detail["tokens"].is_object());
    EXPECT_FALSE(detail["tokenPaths"].empty());
    EXPECT_TRUE(detail["palette"]["roles"].is_array());

    auto missing = call_tool(server, "describe_style",
                             {{"manifest", kPackManifest}, {"name", "no-such-style"}});
    EXPECT_FALSE(missing["success"].get<bool>());
    EXPECT_EQ(missing["diagnostics"][0]["code"], "project.style.unknown");
}

TEST(MCPTools, TemplateDirectoryListsAndDescribesTemplates)
{
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    auto list = call_tool(server, "list_templates", {{"manifest", kPackManifest}});
    EXPECT_EQ(list["schema"], "pml.templates/1");
    EXPECT_TRUE(list["success"].get<bool>()) << list.dump(2);
    ASSERT_TRUE(list["templates"].is_array());
    EXPECT_GE(list["templates"].size(), 8u);
    bool has_icon = false;
    for (const auto& t : list["templates"]) {
        if (t.value("name", "") == "icon.item") {
            has_icon = true;
            EXPECT_EQ(t.value("category", ""), "icon");
            EXPECT_TRUE(t["params"].is_number_integer()) << "list output carries a param count, not the schema";
        }
    }
    EXPECT_TRUE(has_icon);

    auto ui_only = call_tool(server, "list_templates",
                             {{"manifest", kPackManifest}, {"category", "ui"}});
    ASSERT_TRUE(ui_only["templates"].is_array());
    EXPECT_FALSE(ui_only["templates"].empty());
    for (const auto& t : ui_only["templates"]) {
        EXPECT_EQ(t.value("category", ""), "ui");
    }

    auto detail = call_tool(server, "describe_template",
                            {{"manifest", kPackManifest}, {"name", "icon.item"}});
    EXPECT_EQ(detail["schema"], "pml.template.describe/1");
    EXPECT_TRUE(detail["success"].get<bool>()) << detail.dump(2);
    EXPECT_TRUE(detail.contains("params"));
    EXPECT_FALSE(detail["requiredParams"].empty());
    EXPECT_EQ(detail["outputs"].value("kind", ""), "single");

    auto missing = call_tool(server, "describe_template",
                             {{"manifest", kPackManifest}, {"name", "no.such"}});
    EXPECT_FALSE(missing["success"].get<bool>());
    EXPECT_EQ(missing["diagnostics"][0]["code"], "project.template.unknown");
}

TEST(MCPTools, InspectAssetReturnsVariantsAndBuildEntry)
{
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    auto doc = call_tool(server, "inspect_asset",
                         {{"manifest", kPackManifest}, {"assetId", "icons/sword"}});
    EXPECT_TRUE(doc["success"].get<bool>()) << doc.dump(2);
    ASSERT_TRUE(doc["variants"].is_array());
    EXPECT_EQ(doc["variants"].size(), 2u);
    EXPECT_EQ(doc["asset"].value("id", ""), "icons/sword");

    auto missing = call_tool(server, "inspect_asset",
                             {{"manifest", kPackManifest}, {"assetId", "icons/nope"}});
    EXPECT_FALSE(missing["success"].get<bool>());
}

TEST(MCPTools, BuildProjectDefaultsToSummaryAndHonoursDetails)
{
    pml::MCPServer server;
    server.handle_message(rpc_request("initialize").dump());

    auto summary = call_tool(server, "build_project",
                             {{"manifest", kPackManifest}, {"filter", "icons/sword"},
                              {"golden", "off"}});
    EXPECT_EQ(summary["schema"], "pml.build.summary/1");
    EXPECT_TRUE(summary["success"].get<bool>()) << summary.dump(2);
    EXPECT_EQ(summary["counts"].value("assets", 0), 2);
    EXPECT_TRUE(summary.contains("timing"));
    EXPECT_TRUE(summary["timing"].contains("phases"));
    EXPECT_TRUE(summary["timing"].contains("durationMs"));
    EXPECT_FALSE(summary.contains("assets")) << "summary must not inline per-asset entries";

    auto details = call_tool(server, "build_project",
                             {{"manifest", kPackManifest}, {"filter", "icons/sword"},
                              {"golden", "off"}, {"details", true}});
    EXPECT_EQ(details["schema"], "pml.assets/1");
    ASSERT_TRUE(details["assets"].is_array());
    EXPECT_EQ(details["assets"].size(), 2u);
    for (const auto& a : details["assets"]) {
        EXPECT_TRUE(a.contains("durationMs"));
    }
}

