// ==========================================================================================================================================================================================================================================═
// MCP Server — JSON-RPC 2.0 over stdio
//
// Ported from pml/mcp_server.py.  Implements 5 tools matching the Python MCP:
//   execute_pml  — execute PML source, return result
//   render_sprite — execute PML and render canvas to sprite file
//   validate     — validate PML source (tokenize + parse only)
//   list_components — list available sprite components (stub)
//   preview_params  — get parameter info for a component (stub)
// ==========================================================================================================================================================================================================================================═

#include "pml/mcp/mcp_server.h"

#include "pml/api/api.h"
#include "pml/core/error.h"
#include "pml/core/types.h"
#include "pml/core/version.h"
#include "pml/graphics/canvas.h"
#include "pml/project/project.h"
#include "pml/sprites/registry.h"
#include "pml/sprites/validator.h"
// (frontend headers not needed directly — validate() delegates to PMLRuntime)

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include <nlohmann/json.hpp>

namespace pml {

namespace {

/// Compact build result for agents: counts + one hint per diagnostic code.
nlohmann::json summarize_build(const ProjectBuildResult& result) {
    nlohmann::json s;
    s["schema"] = "pml.build.summary/1";
    s["success"] = result.success;
    s["published"] = result.published;
    s["out"] = result.out_dir;
    s["project"] = result.report.value("project", "");
    int built = 0, cached = 0, failed = 0;
    if (result.report.contains("assets") && result.report["assets"].is_array()) {
        for (const auto& a : result.report["assets"]) {
            const std::string status = a.value("status", "");
            if (status == "built") ++built;
            else if (status == "cached") ++cached;
            else ++failed;
        }
    }
    int errors = 0, warnings = 0;
    nlohmann::json groups = nlohmann::json::object();
    nlohmann::json hints = nlohmann::json::array();
    std::set<std::string> seen;
    for (const auto& d : result.diagnostics) {
        if (d.severity == "error") ++errors;
        else if (d.severity == "warning") ++warnings;
        groups[d.code] = groups.value(d.code, 0) + 1;
        if (!seen.insert(d.code).second) continue;
        nlohmann::json h{{"code", d.code}, {"severity", d.severity}, {"message", d.message}};
        if (!d.asset_id.empty()) h["assetId"] = d.asset_id;
        if (!d.hint.empty()) h["hint"] = d.hint;
        hints.push_back(std::move(h));
    }
    s["counts"] = nlohmann::json{{"assets", result.report.value("assets", nlohmann::json::array()).size()},
                                 {"built", built},
                                 {"cached", cached},
                                 {"failed", failed},
                                 {"errors", errors},
                                 {"warnings", warnings}};
    s["groups"] = std::move(groups);
    s["hints"] = std::move(hints);
    s["previews"] = result.report.value("previews", nlohmann::json::array());
    s["timing"] = result.report.value("timing", nlohmann::json::object());
    s["golden"] = result.report.value("golden", nlohmann::json::object());
    if (result.published) s["report"] = result.out_dir + "/assets.json";
    return s;
}

} // namespace

// ==========================================================================================================================================================================================================================================═
// Construction / Destruction
// ==========================================================================================================================================================================================================================================═

MCPServer::MCPServer()
    : m_runtime(std::make_unique<PMLRuntime>())
{
}

MCPServer::~MCPServer() = default;

// ==========================================================================================================================================================================================================================================═
// Message Framing (Content-Length header + JSON body)
// ==========================================================================================================================================================================================================================================═

bool MCPServer::read_framed_message(std::istream& in, std::string& body) {
    // Read headers until we find Content-Length or hit EOF
    constexpr std::size_t kMaxMessageBytes = 64u * 1024u * 1024u;
    std::size_t content_length = 0;
    bool has_content_length = false;
    std::string line;

    while (true) {
        if (!std::getline(in, line)) {
            return false;
        }

        // Strip trailing \r (from \r\n line ending)
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.empty()) {
            break;
        }

        // Parse Content-Length header (case-insensitive)
        // "Content-Length:" is 15 characters
        if (line.size() >= 15) {
            std::string prefix = line.substr(0, 15);
            std::transform(prefix.begin(), prefix.end(), prefix.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (prefix == "content-length:") {
                std::string_view value(line.data() + 15, line.size() - 15);
                const auto first = value.find_first_not_of(" \t");
                if (first != std::string_view::npos) {
                    value.remove_prefix(first);
                }
                const auto last = value.find_last_not_of(" \t");
                if (last != std::string_view::npos) {
                    value = value.substr(0, last + 1);
                } else {
                    value = {};
                }

                std::size_t parsed = 0;
                const auto [ptr, ec] =
                    std::from_chars(value.data(), value.data() + value.size(), parsed);
                if (ec == std::errc() && ptr == value.data() + value.size()
                    && parsed <= kMaxMessageBytes)
                {
                    content_length = parsed;
                    has_content_length = true;
                }
                // Malformed or oversized values are ignored instead of throwing.
            }
        }
    }

    body.clear();
    if (!has_content_length || content_length == 0) {
        return false;
    }

    // Read exactly content_length bytes of JSON body
    body.resize(content_length);
    in.read(body.data(), static_cast<std::streamsize>(content_length));
    if (static_cast<std::size_t>(in.gcount()) != content_length) {
        body.clear();
        return false;
    }

    return true;
}

void MCPServer::write_framed_message(std::ostream& out, const std::string& body) {
    out << "Content-Length: " << body.size() << "\r\n\r\n" << body << std::flush;
}

// ==========================================================================================================================================================================================================================================═
// JSON-RPC Error / Result Envelopes
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::make_error(
    int code,
    const std::string& message,
    nlohmann::json data)
{
    nlohmann::json err;
    err["code"] = code;
    err["message"] = message;
    if (!data.is_null()) {
        err["data"] = std::move(data);
    }
    return err;
}

nlohmann::json MCPServer::make_result(
    const nlohmann::json& id,
    nlohmann::json result)
{
    nlohmann::json resp;
    resp["jsonrpc"] = "2.0";
    resp["id"] = id;
    resp["result"] = std::move(result);
    return resp;
}

nlohmann::json MCPServer::make_error_response(
    const nlohmann::json& id,
    int code,
    const std::string& message,
    nlohmann::json data)
{
    nlohmann::json resp;
    resp["jsonrpc"] = "2.0";
    resp["id"] = id;
    resp["error"] = make_error(code, message, std::move(data));
    return resp;
}

// ==========================================================================================================================================================================================================================================═
// Request Dispatch
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::dispatch(const nlohmann::json& request) {
    // ---- Validate JSON-RPC 2.0 request ------------------------------------------------------------------------
    if (!request.is_object()) {
        return make_error_response(nullptr, -32600, "Invalid Request: expected object");
    }

    auto it_jsonrpc = request.find("jsonrpc");
    if (it_jsonrpc == request.end() || !it_jsonrpc->is_string()
        || it_jsonrpc->get<std::string>() != "2.0")
    {
        return make_error_response(
            request.value("id", nullptr), -32600, "Invalid Request: jsonrpc must be '2.0'");
    }

    // ---- Notifications (no id field) — no response ------------------------------------------------
    auto it_id = request.find("id");
    if (it_id == request.end()) {
        // This is a notification — silently ignore
        return {};
    }
    const nlohmann::json& id = *it_id;

    auto it_method = request.find("method");
    if (it_method == request.end() || !it_method->is_string()) {
        return make_error_response(id, -32600, "Invalid Request: method required");
    }
    std::string method = it_method->get<std::string>();

    nlohmann::json params = nlohmann::json::object();
    auto it_params = request.find("params");
    if (it_params != request.end()) {
        params = *it_params;
    }

    // ---- Dispatch known methods ------------------------------------------------------------------------------------─
    nlohmann::json result;

    if (method == "initialize") {
        result = handle_initialize(params);
    } else if (method == "tools/list") {
        if (!m_initialized) {
            return make_error_response(id, -32000, "Server not initialized");
        }
        result = handle_tools_list();
    } else if (method == "tools/call") {
        if (!m_initialized) {
            return make_error_response(id, -32000, "Server not initialized");
        }
        result = handle_tools_call(params);
    } else {
        return make_error_response(id, -32601, "Method not found: " + method);
    }

    return make_result(id, std::move(result));
}

// ==========================================================================================================================================================================================================================================═
// MCP Handlers: initialize
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::handle_initialize(const nlohmann::json& /*params*/) {
    m_initialized = true;

    nlohmann::json capabilities;
    capabilities["tools"] = nlohmann::json::object();

    nlohmann::json server_info;
    server_info["name"] = "pml-mcp";
    server_info["version"] = pml::kVersion;

    nlohmann::json result;
    result["protocolVersion"] = "2024-11-05";
    result["capabilities"] = std::move(capabilities);
    result["serverInfo"] = std::move(server_info);
    return result;
}

// ==========================================================================================================================================================================================================================================═
// MCP Handlers: tools/list
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::handle_tools_list() {
    nlohmann::json tools = nlohmann::json::array();

    // ---- Tool 1: execute_pml --------------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "execute_pml";
        tool["description"] =
            "Execute PML source code and return the result. "
            "Use this to run any PML code: define variables, call functions, "
            "create graphics, set up animation timelines, etc. "
            "Environment persists across calls — previous definitions are visible.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["source"]["type"] = "string";
        props["source"]["description"] = "PML source code to execute";
        schema["properties"] = std::move(props);

        nlohmann::json required = nlohmann::json::array();
        required.push_back("source");
        schema["required"] = std::move(required);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 2: render_sprite ----------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "render_sprite";
        tool["description"] =
            "Execute PML source and render the canvas to a PNG sprite file. "
            "The source should set up a canvas with (sprite-canvas ...), "
            "add graphics with (add ...), then this tool handles rendering. "
            "Returns the output file path and metadata.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["source"]["type"] = "string";
        props["source"]["description"] = "PML source code to execute and render";
        props["name"]["type"] = "string";
        props["name"]["description"] = "Output sprite name (without extension)";
        props["name"]["default"] = "sprite";
        schema["properties"] = std::move(props);

        nlohmann::json required = nlohmann::json::array();
        required.push_back("source");
        schema["required"] = std::move(required);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 3: validate ------------------------------------------------------------------------------------------------─
    {
        nlohmann::json tool;
        tool["name"] = "validate";
        tool["description"] =
            "Validate PML source code without executing it. "
            "Checks lexing, parsing, and macro expansion for errors. "
            "Safe to use on untrusted or incomplete code.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["source"]["type"] = "string";
        props["source"]["description"] = "PML source code to validate";
        schema["properties"] = std::move(props);

        nlohmann::json required = nlohmann::json::array();
        required.push_back("source");
        schema["required"] = std::move(required);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 4: list_components ------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "list_components";
        tool["description"] =
            "List available sprite components with parameter specs. "
            "Optionally filter by category: 'character', 'items', 'ui', or 'scene'. "
            "Returns component names, categories, and their parameters.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["category"]["type"] = "string";
        props["category"]["description"] =
            "Optional category filter: 'character', 'items', 'ui', or 'scene'";
        schema["properties"] = std::move(props);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 5: preview_params ------------------------------------------------------------------------------------─
    {
        nlohmann::json tool;
        tool["name"] = "preview_params";
        tool["description"] =
            "Get the full parameter specification for a specific component. "
            "Includes types, default values, and allowed values for every parameter. "
            "Use this before generating PML code that uses a component.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["component"]["type"] = "string";
        props["component"]["description"] = "Component name to inspect";
        schema["properties"] = std::move(props);

        nlohmann::json required = nlohmann::json::array();
        required.push_back("component");
        schema["required"] = std::move(required);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 6: inspect_pml --------------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "inspect_pml";
        tool["description"] =
            "Execute PML source and return a versioned editor-protocol envelope "
            "(pml.editor/1): diagnostics, output files, scene tree with source "
            "ranges, compositions and timeline summary. Intended for editor/UI "
            "integration and source-to-preview navigation.";

        nlohmann::json schema;
        schema["type"] = "object";

        nlohmann::json props;
        props["source"]["type"] = "string";
        props["source"]["description"] = "PML source code to execute and inspect";
        props["filename"]["type"] = "string";
        props["filename"]["description"] = "Optional filename used in diagnostics and source spans";
        props["include_scene"]["type"] = "boolean";
        props["include_scene"]["description"] = "Include the scene snapshot (default true)";
        schema["properties"] = std::move(props);

        nlohmann::json required = nlohmann::json::array();
        required.push_back("source");
        schema["required"] = std::move(required);

        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 7: describe_project ------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "describe_project";
        tool["description"] =
            "Describe a PML project manifest (pml.project/1): resolved assets, "
            "variants, style packs, output directory and sheets without rendering. "
            "Returns a pml.describe/1 JSON document.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        props["filter"]["type"] = "string";
        props["filter"]["description"] = "Optional glob on asset id";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 8: validate_project ------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "validate_project";
        tool["description"] =
            "Statically validate a PML project manifest, styles, templates and "
            "asset parameters without rendering. Returns a pml.validate/1 JSON document.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        props["filter"]["type"] = "string";
        props["filter"]["description"] = "Optional glob on asset id";
        props["strict"]["type"] = "boolean";
        props["strict"]["description"] = "Treat warnings as errors";
        props["render"]["type"] = "boolean";
        props["render"]["description"] =
            "Render into staging and run the image/animation/metadata rules; nothing is published";
        props["golden"]["type"] = "string";
        props["golden"]["enum"] = nlohmann::json::array({"off", "check", "update"});
        props["golden"]["description"] = "Golden baseline mode when rendering (default: check)";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 9: build_project ---------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "build_project";
        tool["description"] =
            "Build a PML project: render assets, write PNG outputs, sheets, "
            "assets.json and cache atomically, then return the pml.assets/1 report. "
            "Set validate=true to run validation only and return pml.validate/1.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        props["filter"]["type"] = "string";
        props["filter"]["description"] = "Optional glob on asset id";
        props["validate"]["type"] = "boolean";
        props["validate"]["description"] = "Validate only, do not build";
        props["preview"]["type"] = "boolean";
        props["preview"]["description"] = "Generate contact sheets";
        props["noCache"]["type"] = "boolean";
        props["noCache"]["description"] = "Force rebuild, ignore cache entries";
        props["strict"]["type"] = "boolean";
        props["strict"]["description"] = "Treat warnings as errors";
        props["jobs"]["type"] = "integer";
        props["jobs"]["description"] = "Worker count hint";
        props["out"]["type"] = "string";
        props["out"]["description"] = "Output directory override (relative to project root)";
        props["golden"]["type"] = "string";
        props["golden"]["enum"] = nlohmann::json::array({"off", "check", "update"});
        props["golden"]["description"] =
            "Golden baseline: off, check drift (default) or update the baseline";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 10: get_contact_sheet ----------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "get_contact_sheet";
        tool["description"] =
            "Build a PML project's review contact sheets (one PNG per family) and "
            "return their paths. Use scale 4 and background white for inspectable "
            "previews, black or checker to judge silhouettes.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        props["family"]["type"] = "string";
        props["family"]["description"] = "Optional family or asset glob, e.g. icons/*";
        props["sheet"]["type"] = "string";
        props["sheet"]["description"] = "Optional sheet id from the manifest";
        props["scale"]["type"] = "integer";
        props["scale"]["description"] = "Preview scale: 1, 2 or 4 (default 1)";
        props["background"]["type"] = "string";
        props["background"]["enum"] = nlohmann::json::array({"checker", "theme", "white", "black"});
        props["background"]["description"] = "Preview backdrop (default checker)";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 11: list_styles ----------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "list_styles";
        tool["description"] =
            "List the style packs a PML project resolves: name, description, version, "
            "base, extends chain, locked token groups, token groups, palette size and "
            "anti-alias mode. Call describe_style for the full token tree.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 12: describe_style -------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "describe_style";
        tool["description"] =
            "Describe one resolved style pack: full token tree, flattened token paths, "
            "constraints (paletteOnly/margin/maxColors/minContrast/lock), palette roles, "
            "ramps and concrete colors.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["name"]["type"] = "string";
        props["name"]["description"] = "Style pack name, e.g. forest-cel";
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        schema["properties"] = std::move(props);
        schema["required"] = nlohmann::json::array({"name"});
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 13: list_templates -------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "list_templates";
        tool["description"] =
            "List templates available to a PML project (built-ins plus manifest "
            "overrides): name, category, title, version, summary, output kind and "
            "parameter count. Optionally filter by category.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        props["category"]["type"] = "string";
        props["category"]["description"] = "Optional category filter, e.g. icon, prop, tile, ui, character, vfx";
        schema["properties"] = std::move(props);
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 14: describe_template ----------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "describe_template";
        tool["description"] =
            "Describe one template: metadata, entry point, params JSON schema, defaults, "
            "required params, output kind and implementation paths. Use before adding "
            "assets that use the template.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["name"]["type"] = "string";
        props["name"]["description"] = "Template name, e.g. icon.item";
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        schema["properties"] = std::move(props);
        schema["required"] = nlohmann::json::array({"name"});
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    // ---- Tool 15: inspect_asset --------------------------------------------------------------------------------------
    {
        nlohmann::json tool;
        tool["name"] = "inspect_asset";
        tool["description"] =
            "Inspect one asset: its manifest entry, resolved variants (params, style, "
            "seed, size, pivot) and the last build entry when <out>/assets.json exists.";

        nlohmann::json schema;
        schema["type"] = "object";
        nlohmann::json props;
        props["assetId"]["type"] = "string";
        props["assetId"]["description"] = "Asset id as written in the manifest, e.g. icons/potion";
        props["manifest"]["type"] = "string";
        props["manifest"]["description"] = "Path to pml.project.json (default: pml.project.json)";
        schema["properties"] = std::move(props);
        schema["required"] = nlohmann::json::array({"assetId"});
        tool["inputSchema"] = std::move(schema);
        tools.push_back(std::move(tool));
    }

    nlohmann::json result;
    result["tools"] = std::move(tools);
    return result;
}

// ==========================================================================================================================================================================================================================================═
// MCP Handlers: tools/call
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::handle_tools_call(const nlohmann::json& params) {
    // Extract tool name
    auto it_name = params.find("name");
    if (it_name == params.end() || !it_name->is_string()) {
        return make_error(-32602, "Invalid params: 'name' required");
    }
    std::string name = it_name->get<std::string>();

    // Extract arguments (optional, default to empty object)
    nlohmann::json args = nlohmann::json::object();
    auto it_args = params.find("arguments");
    if (it_args != params.end() && it_args->is_object()) {
        args = *it_args;
    }

    // Dispatch to tool implementation
    nlohmann::json tool_result;
    if (name == "execute_pml") {
        tool_result = tool_execute_pml(args);
    } else if (name == "inspect_pml") {
        tool_result = tool_inspect_pml(args);
    } else if (name == "render_sprite") {
        tool_result = tool_render_sprite(args);
    } else if (name == "validate") {
        tool_result = tool_validate(args);
    } else if (name == "list_components") {
        tool_result = tool_list_components(args);
    } else if (name == "preview_params") {
        tool_result = tool_preview_params(args);
    } else if (name == "describe_project") {
        tool_result = tool_describe_project(args);
    } else if (name == "build_project") {
        tool_result = tool_build_project(args);
    } else if (name == "validate_project") {
        tool_result = tool_validate_project(args);
    } else if (name == "get_contact_sheet") {
        tool_result = tool_get_contact_sheet(args);
    } else if (name == "list_styles") {
        tool_result = tool_list_styles(args);
    } else if (name == "describe_style") {
        tool_result = tool_describe_style(args);
    } else if (name == "list_templates") {
        tool_result = tool_list_templates(args);
    } else if (name == "describe_template") {
        tool_result = tool_describe_template(args);
    } else if (name == "inspect_asset") {
        tool_result = tool_inspect_asset(args);
    } else {
        return make_error(-32602, "Unknown tool: " + name);
    }

    // Wrap tool result in MCP content array
    nlohmann::json content_item;
    content_item["type"] = "text";
    content_item["text"] = tool_result.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);

    nlohmann::json content = nlohmann::json::array();
    content.push_back(std::move(content_item));

    nlohmann::json result;
    result["content"] = std::move(content);
    return result;
}

// ==========================================================================================================================================================================================================================================═
// Tool: execute_pml
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::tool_execute_pml(const nlohmann::json& args) {
    auto it_source = args.find("source");
    if (it_source == args.end() || !it_source->is_string()) {
        return {{"success", false}, {"value", nullptr},
                {"error", {{"type", "ArgumentError"},
                           {"message", "Missing required argument: 'source'"},
                           {"hint", "Provide a 'source' string containing PML code."}}}};
    }

    std::string source = it_source->get<std::string>();
    auto result = m_runtime->execute_pml(source);
    return result;
}

// ==========================================================================================================================================================================================================================================═
// Tool: inspect_pml
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::tool_inspect_pml(const nlohmann::json& args) {
    auto it_source = args.find("source");
    if (it_source == args.end() || !it_source->is_string()) {
        return {{"protocol", "pml.editor/1"},
                {"success", false},
                {"diagnostics", nlohmann::json::array({{
                    {"severity", "error"},
                    {"type", "ArgumentError"},
                    {"message", "Missing required argument: 'source'"},
                }})}};
    }

    nlohmann::json options = nlohmann::json::object();
    auto it_filename = args.find("filename");
    if (it_filename != args.end() && it_filename->is_string()) {
        options["filename"] = it_filename->get<std::string>();
    }
    auto it_scene = args.find("include_scene");
    if (it_scene != args.end() && it_scene->is_boolean()) {
        options["include_scene"] = it_scene->get<bool>();
    }

    return m_runtime->execute_document(it_source->get<std::string>(), options);
}

// ==========================================================================================================================================================================================================================================═
// Tool: render_sprite
// ==========================================================================================================================================================================================================================================═

namespace {
bool parse_png_dimensions(const std::string& path, int& width, int& height) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    unsigned char header[24] = {};
    in.read(reinterpret_cast<char*>(header), sizeof(header));
    if (in.gcount() != sizeof(header)) {
        return false;
    }
    static constexpr unsigned char kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (std::memcmp(header, kPngSig, 8) != 0 || std::memcmp(header + 12, "IHDR", 4) != 0) {
        return false;
    }
    auto read_u32_be = [](const unsigned char* p) -> int {
        return (static_cast<int>(p[0]) << 24) | (static_cast<int>(p[1]) << 16)
               | (static_cast<int>(p[2]) << 8) | static_cast<int>(p[3]);
    };
    width = read_u32_be(header + 16);
    height = read_u32_be(header + 20);
    return width > 0 && height > 0;
}
}  // namespace

nlohmann::json MCPServer::tool_render_sprite(const nlohmann::json& args) {
    auto it_source = args.find("source");
    if (it_source == args.end() || !it_source->is_string()) {
        return {{"success", false}, {"error", "Missing required argument: 'source'"}};
    }

    std::string source = it_source->get<std::string>();

    // Execute the PML source — the (render ...) builtin produces the file
    // as a side effect.
    nlohmann::json exec_result = m_runtime->execute_pml(source);

    if (!exec_result.value("success", false)) {
        return exec_result;
    }

    // Read output files tracked by the runtime context after execution.
    const auto& files = m_runtime->context().output_files;

    // Prefer the last rendered image file (skip .meta.json sidecar files).
    auto is_image_path = [](const std::string& path) {
        const auto dot = path.find_last_of('.');
        if (dot == std::string::npos) {
            return false;
        }
        std::string ext = path.substr(dot + 1);
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "gif" || ext == "bmp"
               || ext == "webp";
    };
    std::string output_file;
    for (auto it = files.rbegin(); it != files.rend(); ++it) {
        if (is_image_path(*it)) {
            output_file = *it;
            break;
        }
    }
    if (output_file.empty() && !files.empty()) {
        output_file = files.back();
    }

    int width = 0;
    int height = 0;
    if (output_file.empty() || !parse_png_dimensions(output_file, width, height)) {
        if (auto canvas = m_runtime->context().current_canvas) {
            width = canvas->width;
            height = canvas->height;
        }
    }

    std::string format = "PNG";
    if (!output_file.empty()) {
        const auto dot = output_file.find_last_of('.');
        if (dot != std::string::npos && dot + 1 < output_file.size()) {
            format = output_file.substr(dot + 1);
            std::transform(format.begin(), format.end(), format.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        }
    }

    // Return JSON matching Python's SpriteAsset format
    nlohmann::json result;
    result["success"] = true;
    result["file"] = output_file;
    result["width"] = width;
    result["height"] = height;
    result["format"] = format;
    result["meta"] = nullptr;
    return result;
}

// ==========================================================================================================================================================================================================================================═
// Tool: validate
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::tool_validate(const nlohmann::json& args) {
    auto it_source = args.find("source");
    if (it_source == args.end() || !it_source->is_string()) {
        nlohmann::json err;
        err["type"] = "ArgumentError";
        err["message"] = "Missing required argument: 'source'";
        nlohmann::json errors = nlohmann::json::array();
        errors.push_back(std::move(err));
        return {{"valid", false}, {"errors", errors}, {"warnings", nlohmann::json::array()}};
    }

    std::string source = it_source->get<std::string>();

    // Delegate to PMLRuntime::validate() — consistent pipeline with other modes.
    auto vr = m_runtime->validate(source);

    nlohmann::json errors = nlohmann::json::array();
    for (const auto& e : vr.errors) {
        errors.push_back(e);
    }

    return {
        {"valid", vr.valid},
        {"errors", errors},
        {"warnings", nlohmann::json::array()},
    };
}

// ==========================================================================================================================================================================================================================================═
// Tool: list_components (stub)
// ==========================================================================================================================================================================================================================================═

// ---- Helper: convert a FieldSpec to a JSON object ------------------------------------------------

static nlohmann::json field_spec_to_json(const std::string& name, const FieldSpec& spec) {
    nlohmann::json j;
    j["name"] = name;
    switch (spec.type) {
        case FieldSpec::Enum:    j["type"] = "enum";    break;
        case FieldSpec::Number:  j["type"] = "number";  break;
        case FieldSpec::Boolean: j["type"] = "boolean"; break;
        case FieldSpec::Color:   j["type"] = "color";   break;
        case FieldSpec::Any:     j["type"] = "any";     break;
    }
    if (spec.enum_values.has_value()) {
        j["values"] = *spec.enum_values;
    }
    j["default"] = value_to_string(spec.default_value);
    if (spec.type == FieldSpec::Number) {
        j["min"] = spec.min_value;
        j["max"] = spec.max_value;
    }
    return j;
}

nlohmann::json MCPServer::tool_list_components(const nlohmann::json& args) {
    // Activate the runtime context so ComponentRegistry::instance() resolves
    // to this server's per-runtime registry (populated during construction).
    PMLContextScope ctx_scope(m_runtime->context());
    auto& registry = ComponentRegistry::instance();
    std::string category = args.value("category", "");

    std::vector<std::string> names;
    if (category.empty()) {
        names = registry.list_components();
    } else {
        names = registry.list_by_category(category);
    }

    nlohmann::json result = nlohmann::json::array();
    for (const auto& name : names) {
        nlohmann::json entry;
        entry["name"] = name;
        auto cat = registry.get_category(name);
        entry["category"] = cat.value_or("");

        // Include parameter schema
        auto schema = registry.get_schema(name);
        if (schema.has_value()) {
            nlohmann::json params = nlohmann::json::array();
            for (const auto& [field_name, spec] : schema->fields()) {
                params.push_back(field_spec_to_json(field_name, spec));
            }
            entry["params"] = std::move(params);
        }

        result.push_back(std::move(entry));
    }
    return result;
}

// ==========================================================================================================================================================================================================================================═
// Tool: preview_params (stub)
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::tool_preview_params(const nlohmann::json& args) {
    // Activate the runtime context so ComponentRegistry::instance() resolves
    // to this server's per-runtime registry.
    PMLContextScope ctx_scope(m_runtime->context());

    std::string component = args.value("component", "");
    if (component.empty()) {
        return {{"error", "Missing required argument: 'component'"}};
    }

    auto& registry = ComponentRegistry::instance();
    if (!registry.has(component)) {
        return {
            {"error", "Unknown component: " + component},
            {"available", registry.list_components()},
        };
    }

    nlohmann::json result;
    result["name"] = component;
    result["category"] = registry.get_category(component).value_or("");

    auto schema = registry.get_schema(component);
    if (schema.has_value()) {
        nlohmann::json params = nlohmann::json::array();
        for (const auto& [field_name, spec] : schema->fields()) {
            params.push_back(field_spec_to_json(field_name, spec));
        }
        result["params"] = std::move(params);
    }

    return result;
}

// ==========================================================================================================================================================================================================================================═
// Tools: describe_project / validate_project / build_project (M2)
// ==========================================================================================================================================================================================================================================═

nlohmann::json MCPServer::tool_describe_project(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string filter = args.value("filter", std::string());
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_describe(manifest, filter, out, diags);
    return out;
}

nlohmann::json MCPServer::tool_validate_project(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string filter = args.value("filter", std::string());
    bool strict = args.value("strict", false);
    const bool details = args.value("details", false);
    if (args.value("render", false)) {
        ProjectBuildOptions opts;
        opts.manifest = manifest;
        opts.filter = filter;
        opts.strict = strict;
        opts.dry_run = true;
        opts.rules = true;
        // Pixel rules need fresh renders: cached entries carry no pixels.
        opts.no_cache = true;
        opts.golden = args.value("golden", std::string("check"));
        ProjectBuildResult result = project_build(opts);
        if (details) return result.report;
        return summarize_build(result);
    }
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_validate(manifest, filter, strict, out, diags);
    if (details) return out;
    nlohmann::json compact;
    compact["schema"] = out.value("schema", "pml.validate/1");
    compact["success"] = out.value("success", false);
    compact["project"] = out.value("project", "");
    compact["assetCount"] = out.value("assetCount", 0);
    compact["filteredAssetCount"] = out.value("filteredAssetCount", 0);
    compact["errors"] = out.value("errors", 0);
    compact["warnings"] = out.value("warnings", 0);
    nlohmann::json counts = nlohmann::json::object();
    nlohmann::json hints = nlohmann::json::array();
    std::set<std::string> seen_codes;
    for (const auto& d : diags) {
        counts[d.code] = counts.value(d.code, 0) + 1;
        if (!seen_codes.insert(d.code).second) continue;
        nlohmann::json h{{"code", d.code}, {"severity", d.severity}, {"message", d.message}};
        if (!d.asset_id.empty()) h["assetId"] = d.asset_id;
        if (!d.hint.empty()) h["hint"] = d.hint;
        hints.push_back(std::move(h));
    }
    compact["groups"] = std::move(counts);
    compact["hints"] = std::move(hints);
    return compact;
}

nlohmann::json MCPServer::tool_build_project(const nlohmann::json& args) {
    ProjectBuildOptions opts;
    opts.manifest = args.value("manifest", std::string("pml.project.json"));
    opts.filter = args.value("filter", std::string());
    opts.preview = args.value("preview", false);
    opts.no_cache = args.value("noCache", false);
    opts.strict = args.value("strict", false);
    opts.jobs = args.value("jobs", 1);
    opts.out_dir = args.value("out", std::string());
    opts.preview_sheet = args.value("sheet", std::string());
    opts.preview_scale = args.value("previewScale", 1);
    opts.preview_background = args.value("previewBackground", std::string("checker"));
    opts.golden = args.value("golden", std::string("check"));

    if (args.value("validate", false)) {
        nlohmann::json out;
        std::vector<ProjectDiagnostic> diags;
        project_validate(opts.manifest, opts.filter, opts.strict, out, diags);
        return out;
    }
    ProjectBuildResult result = project_build(opts);
    if (args.value("details", false)) return result.report;
    return summarize_build(result);
}

nlohmann::json MCPServer::tool_get_contact_sheet(const nlohmann::json& args) {
    ProjectBuildOptions opts;
    opts.manifest = args.value("manifest", std::string("pml.project.json"));
    opts.filter = args.value("family", std::string());
    opts.preview = true;
    opts.preview_sheet = args.value("sheet", std::string());
    opts.preview_scale = args.value("scale", 1);
    opts.preview_background = args.value("background", std::string("checker"));
    ProjectBuildResult result = project_build(opts);

    nlohmann::json out;
    out["success"] = result.success;
    out["out"] = result.out_dir;
    out["previews"] = nlohmann::json::array();
    for (const auto& rel : result.previews) {
        std::filesystem::path abs = std::filesystem::path(result.out_dir) / rel;
        out["previews"].push_back(abs.lexically_normal().string());
    }
    out["diagnostics"] = result.report.value("diagnostics", nlohmann::json::array());
    return out;
}

nlohmann::json MCPServer::tool_list_styles(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_list_styles(manifest, out, diags);
    return out;
}

nlohmann::json MCPServer::tool_describe_style(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string name = args.value("name", std::string());
    if (name.empty()) {
        return nlohmann::json{{"schema", "pml.style.describe/1"},
                              {"success", false},
                              {"error", "name is required"}};
    }
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_describe_style(manifest, name, out, diags);
    return out;
}

nlohmann::json MCPServer::tool_list_templates(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string category = args.value("category", std::string());
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_list_templates(manifest, category, out, diags);
    return out;
}

nlohmann::json MCPServer::tool_describe_template(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string name = args.value("name", std::string());
    if (name.empty()) {
        return nlohmann::json{{"schema", "pml.template.describe/1"},
                              {"success", false},
                              {"error", "name is required"}};
    }
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_describe_template(manifest, name, out, diags);
    return out;
}

nlohmann::json MCPServer::tool_inspect_asset(const nlohmann::json& args) {
    std::string manifest = args.value("manifest", std::string("pml.project.json"));
    std::string asset_id = args.value("assetId", std::string());
    if (asset_id.empty()) {
        return nlohmann::json{{"schema", "pml.inspect/1"},
                              {"success", false},
                              {"error", "assetId is required"}};
    }
    nlohmann::json out;
    std::vector<ProjectDiagnostic> diags;
    project_inspect(manifest, asset_id, out, diags);
    return out;
}

// ==========================================================================================================================================================================================================================================═
// Main Loop
// ==========================================================================================================================================================================================================================================═

std::string MCPServer::handle_message(const std::string& body) {
    if (body.empty()) {
        return {};
    }

    // Parse without throwing so malformed input cannot escape the handler.
    nlohmann::json request = nlohmann::json::parse(body, nullptr, false);
    if (request.is_discarded()) {
        return make_error_response(nullptr, -32700, "Parse error: invalid JSON").dump();
    }

    nlohmann::json response;
    try {
        response = dispatch(request);
    } catch (const std::exception& e) {
        response = make_error_response(nullptr, -32603, "Internal error: " + std::string(e.what()));
    } catch (...) {
        response = make_error_response(nullptr, -32603, "Internal error");
    }

    // Notifications produce no response
    if (response.empty()) {
        return {};
    }

    return response.dump();
}

void MCPServer::run() {
    // Main request/response loop
    while (true) {
        std::string body;
        if (!read_framed_message(std::cin, body)) {
            // EOF or invalid framing — exit
            break;
        }

        std::string response = handle_message(body);
        if (!response.empty()) {
            write_framed_message(std::cout, response);
        }
    }
}

}  // namespace pml
