// ==========================================================================================================================================================================================================================================═
// MCP server tests — framing robustness, JSON-RPC dispatch and render_sprite metadata
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/core/version.h"
#include "pml/mcp/mcp_server.h"

#include <nlohmann/json.hpp>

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
    EXPECT_EQ(list["result"]["tools"].size(), 6u);
    bool has_inspect = false;
    for (const auto& tool : list["result"]["tools"]) {
        if (tool.value("name", "") == "inspect_pml") {
            has_inspect = true;
        }
    }
    EXPECT_TRUE(has_inspect);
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
