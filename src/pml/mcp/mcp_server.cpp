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
#include "pml/sprites/registry.h"
#include "pml/sprites/validator.h"
// (frontend headers not needed directly — validate() delegates to PMLRuntime)

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include <nlohmann/json.hpp>

namespace pml {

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
