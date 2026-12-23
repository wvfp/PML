// ==========================================================================================================================================================================================================================================═
// PML Project Model & Validation — manifest loader, template metadata, style
// resolution, job expansion, describe / validate / inspect / init.
// ==========================================================================================================================================================================================================================================═

#include "project_internal.h"

#include "pml/api/context.h"
#include "pml/core/version.h"
#include "pml/sprites/style.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <unordered_set>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pml {

namespace pd = project_detail;
namespace fs = std::filesystem;
using pd::add_diag;
using pd::json;

// ==========================================================================================================================================================================================================================================═
// Diagnostics
// ==========================================================================================================================================================================================================================================═

namespace project_detail {

void add_diag(std::vector<ProjectDiagnostic>& diags, const std::string& severity,
              const std::string& code, const std::string& message,
              const std::string& hint, const std::string& asset_id,
              const std::string& file, int line, int column,
              const std::string& rule) {
    ProjectDiagnostic d;
    d.severity = severity;
    d.code = code;
    d.rule = rule;
    d.message = message;
    d.hint = hint;
    d.asset_id = asset_id;
    d.file = file;
    d.line = line;
    d.column = column;
    diags.push_back(std::move(d));
}

bool has_errors(const std::vector<ProjectDiagnostic>& diags) {
    for (const auto& d : diags) {
        if (d.severity == "error") return true;
    }
    return false;
}

bool has_contract_errors(const std::vector<ProjectDiagnostic>& diags) {
    for (const auto& d : diags) {
        if (d.severity != "error") continue;
        if (d.code.rfind("project.manifest", 0) == 0 ||
            d.code.rfind("project.schema", 0) == 0 ||
            d.code.rfind("project.io", 0) == 0 ||
            d.code.rfind("project.path", 0) == 0) {
            return true;
        }
    }
    return false;
}

bool is_code_token(const std::string& s) {
    if (s.empty() || s.front() < 'a' || s.front() > 'z') return false;
    bool has_dot = false;
    for (char c : s) {
        if (c == '.') {
            has_dot = true;
        } else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                     c == '-' || c == '_')) {
            return false;
        }
    }
    return has_dot;
}

std::string normalize_code(const std::string& message, const std::string& fallback) {
    // Messages are usually "<code>: <text>"; extract the dotted code prefix.
    const std::size_t pos = message.find(':');
    if (pos != std::string::npos && pos < 64) {
        const std::string prefix = trim_ascii(message.substr(0, pos));
        if (is_code_token(prefix)) return prefix;
    }
    const std::size_t sp = message.find(' ');
    if (sp != std::string::npos && sp < 64) {
        const std::string prefix = trim_ascii(message.substr(0, sp));
        if (is_code_token(prefix)) return prefix;
    }
    return fallback;
}

int exit_code_for(const std::vector<ProjectDiagnostic>& diags, bool strict) {
    bool err = false;
    bool warn = false;
    for (const auto& d : diags) {
        if (d.severity == "error") err = true;
        if (d.severity == "warning") warn = true;
    }
    if (err) return has_contract_errors(diags) ? 2 : 1;
    if (strict && warn) return 1;
    return 0;
}

// ==========================================================================================================================================================================================================================================═
// SHA-256 (FIPS 180-4)
// ==========================================================================================================================================================================================================================================═

static inline std::uint32_t rotr32(std::uint32_t x, int n) {
    return (x >> n) | (x << (32 - n));
}

std::string sha256_hex(const std::string& bytes) {
    static constexpr std::array<std::uint32_t, 64> K = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    std::uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                          0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};

    std::string msg = bytes;
    const std::uint64_t bit_len = static_cast<std::uint64_t>(msg.size()) * 8;
    msg.push_back(static_cast<char>(0x80));
    while (msg.size() % 64 != 56) msg.push_back('\0');
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<char>((bit_len >> (i * 8)) & 0xFF));
    }

    for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        std::uint32_t w[64]{};
        for (int i = 0; i < 16; ++i) {
            const auto* p = reinterpret_cast<const unsigned char*>(msg.data() + chunk + i * 4);
            w[i] = (static_cast<std::uint32_t>(p[0]) << 24) |
                   (static_cast<std::uint32_t>(p[1]) << 16) |
                   (static_cast<std::uint32_t>(p[2]) << 8) |
                   static_cast<std::uint32_t>(p[3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            const std::uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 8; ++i) {
        for (int j = 3; j >= 0; --j) {
            const unsigned char byte = (h[i] >> (j * 8)) & 0xFF;
            out.push_back(hex[byte >> 4]);
            out.push_back(hex[byte & 0xF]);
        }
    }
    return out;
}

std::string sha256_file(const fs::path& path, bool* ok) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (ok) *ok = false;
        return {};
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (ok) *ok = true;
    return sha256_hex(ss.str());
}

std::string canonical_json(const json& j) {
    return j.dump();
}

bool read_text_file(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool write_text_file(const fs::path& path, const std::string& content) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return out.good();
}

bool read_json_file(const fs::path& path, json& out, std::string& error) {
    std::string text;
    if (!read_text_file(path, text)) {
        error = "cannot read file: " + path.string();
        return false;
    }
    try {
        out = json::parse(text);
    } catch (const std::exception& e) {
        error = std::string("JSON parse error: ") + e.what();
        return false;
    }
    return true;
}

bool glob_match(const std::string& pattern, const std::string& text) {
    // Recursive matching with memoization; '*' does not cross '/', '**' does.
    const std::size_t n = pattern.size(), m = text.size();
    std::vector<int8_t> memo((n + 1) * (m + 1), -1);
    auto rec = [&](auto&& self, std::size_t i, std::size_t j) -> bool {
        const std::size_t idx = i * (m + 1) + j;
        if (memo[idx] != -1) return memo[idx] == 1;
        bool res = false;
        if (i == n) {
            res = (j == m);
        } else if (pattern[i] == '*') {
            if (i + 1 < n && pattern[i + 1] == '*') {
                // '**/' also matches zero directories.
                std::size_t ni = i + 2;
                if (ni < n && pattern[ni] == '/') {
                    res = self(self, ni + 1, j);
                }
                if (!res) res = self(self, ni, j);
                if (!res && j < m) res = self(self, i, j + 1);
            } else {
                if (self(self, i + 1, j)) res = true;
                else if (j < m && text[j] != '/') res = self(self, i, j + 1);
            }
        } else if (j < m && (pattern[i] == '?' ? text[j] != '/' : pattern[i] == text[j])) {
            res = self(self, i + 1, j + 1);
        }
        memo[idx] = res ? 1 : 0;
        return res;
    };
    return rec(rec, 0, 0);
}

std::string lower_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim_ascii(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool parse_semver(const std::string& s) {
    static const std::regex re(R"(^[0-9]+\.[0-9]+\.[0-9]+([+-][0-9A-Za-z.-]+)?$)");
    return std::regex_match(s, re);
}

bool is_valid_project_name(const std::string& s) {
    static const std::regex re(R"(^[A-Za-z0-9][A-Za-z0-9._-]*$)");
    return std::regex_match(s, re);
}
bool is_valid_pack_name(const std::string& s) {
    static const std::regex re(R"(^[a-z][a-z0-9-]*$)");
    return std::regex_match(s, re);
}
bool is_valid_template_name(const std::string& s) {
    static const std::regex re(R"(^[a-z][a-z0-9-]*(\.[a-z][a-z0-9-]*)+$)");
    return std::regex_match(s, re);
}
bool is_valid_asset_id(const std::string& s) {
    static const std::regex re(R"(^[a-z0-9][a-z0-9._-]*(/[a-z0-9][a-z0-9._-]*)*$)");
    return std::regex_match(s, re);
}
bool is_valid_variant_id(const std::string& s) {
    static const std::regex re(R"(^[a-z0-9][a-z0-9._-]*$)");
    return std::regex_match(s, re);
}
bool is_valid_resource_id(const std::string& s) {
    return is_valid_variant_id(s);
}

bool is_safe_rel_path(const std::string& s) {
    if (s.empty() || s.size() > 1024) return false;
    if (s[0] == '/' || s[0] == '\\') return false;
    if (s.find('\\') != std::string::npos) return false;
    if (s.find(':') != std::string::npos) return false;
    const fs::path p(s);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p) {
        if (part == "..") return false;
    }
    return true;
}

bool is_safe_output_path(const std::string& s) {
    if (!is_safe_rel_path(s)) return false;
    // No wildcard / control characters and not a bare directory-like path.
    for (char c : s) {
        if (c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
        if (static_cast<unsigned char>(c) < 0x20) return false;
    }
    return true;
}

bool is_hex_color(const std::string& s) {
    if (s.size() != 4 && s.size() != 7 && s.size() != 9) return false;
    if (s[0] != '#') return false;
    for (std::size_t i = 1; i < s.size(); ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

bool is_unit_point(const json& v) {
    if (!v.is_array() || v.size() != 2) return false;
    for (const auto& e : v) {
        if (!e.is_number()) return false;
        const double d = e.get<double>();
        if (d < 0.0 || d > 1.0) return false;
    }
    return true;
}

bool is_size_pair(const json& v) {
    if (!v.is_array() || v.size() != 2) return false;
    for (const auto& e : v) {
        if (!e.is_number_integer()) return false;
        const int64_t n = e.get<int64_t>();
        if (n < 1 || n > 16384) return false;
    }
    return true;
}

std::string color_hex_or(const json& v, const std::string& fallback) {
    if (v.is_string() && is_hex_color(v.get<std::string>())) return v.get<std::string>();
    return fallback;
}

json CollisionBox::to_json() const {
    json j = json::object();
    if (name) j["name"] = *name;
    j["x"] = x;
    j["y"] = y;
    j["w"] = w;
    j["h"] = h;
    return j;
}

// ==========================================================================================================================================================================================================================================═
// Template metadata loading
// ==========================================================================================================================================================================================================================================═

static const std::set<std::string> kTemplateKeys = {
    "schema", "name", "version", "title", "description", "category", "tags",
    "implementation", "entry", "defaults", "params", "outputs", "constraints",
    "examples", "preview", "extensions"};
static const std::set<std::string> kCategories = {
    "icon", "prop", "tile", "ui", "character", "vfx", "background", "other"};
static const std::set<std::string> kParamTypes = {
    "string", "number", "integer", "boolean", "array", "object"};
static const std::set<std::string> kOutputKinds = {"single", "frames", "states"};

static bool validate_template_constraints(const json& j, std::vector<ProjectDiagnostic>& diags,
                                          const std::string& file, const std::string& name) {
    if (!j.is_object()) {
        add_diag(diags, "error", "project.template.invalid", "template constraints must be an object",
                 "", "", file);
        return false;
    }
    bool ok = true;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        if (k != "paletteOnly" && k != "margin" && k != "minContrast" && k != "maxColors") {
            add_diag(diags, "error", "project.template.invalid",
                     "unknown template constraint field '" + k + "'", "", name, file);
            ok = false;
        } else if (k == "paletteOnly" && !v.is_boolean()) {
            add_diag(diags, "error", "project.template.invalid",
                     "template constraint 'paletteOnly' must be boolean", "", name, file);
            ok = false;
        } else if (k == "margin" && (!v.is_number_integer() || v.get<int64_t>() < 0 ||
                                      v.get<int64_t>() > 4096)) {
            add_diag(diags, "error", "project.template.invalid",
                     "template constraint 'margin' must be an integer in [0, 4096]", "", name, file);
            ok = false;
        } else if (k == "minContrast" && (!v.is_number() || v.get<double>() < 0.0 ||
                                           v.get<double>() > 21.0)) {
            add_diag(diags, "error", "project.template.invalid",
                     "template constraint 'minContrast' must be a number in [0, 21]", "", name, file);
            ok = false;
        } else if (k == "maxColors" && (!v.is_number_integer() || v.get<int64_t>() < 1 ||
                                         v.get<int64_t>() > 4096)) {
            add_diag(diags, "error", "project.template.invalid",
                     "template constraint 'maxColors' must be an integer in [1, 4096]", "", name, file);
            ok = false;
        }
    }
    return ok;
}

static bool validate_param_schema(const std::string& pname, const json& spec,
                                  std::vector<ProjectDiagnostic>& diags,
                                  const std::string& file, const std::string& tname) {
    if (!spec.is_object() || spec.empty()) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' schema must be a non-empty object", "", tname, file);
        return false;
    }
    bool ok = true;
    if (spec.contains("type")) {
        if (!spec["type"].is_string() || !kParamTypes.count(spec["type"].get<std::string>())) {
            add_diag(diags, "error", "project.template.invalid",
                     "param '" + pname + "' has invalid type", "", tname, file);
            ok = false;
        }
    } else {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' is missing 'type'", "", tname, file);
        ok = false;
    }
    if (spec.contains("enum")) {
        if (!spec["enum"].is_array() || spec["enum"].empty()) {
            add_diag(diags, "error", "project.template.invalid",
                     "param '" + pname + "' enum must be a non-empty array", "", tname, file);
            ok = false;
        }
    }
    if (spec.contains("minimum") && !spec["minimum"].is_number()) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' minimum must be a number", "", tname, file);
        ok = false;
    }
    if (spec.contains("maximum") && !spec["maximum"].is_number()) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' maximum must be a number", "", tname, file);
        ok = false;
    }
    if (spec.contains("minItems") && (!spec["minItems"].is_number_integer() ||
                                       spec["minItems"].get<int64_t>() < 0)) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' minItems must be a non-negative integer", "", tname, file);
        ok = false;
    }
    if (spec.contains("maxItems") && (!spec["maxItems"].is_number_integer() ||
                                       spec["maxItems"].get<int64_t>() < 0)) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' maxItems must be a non-negative integer", "", tname, file);
        ok = false;
    }
    if (spec.contains("description") && !spec["description"].is_string()) {
        add_diag(diags, "error", "project.template.invalid",
                 "param '" + pname + "' description must be a string", "", tname, file);
        ok = false;
    }
    return ok;
}

static bool parse_template_metadata(const json& j, const fs::path& meta_path,
                                    const fs::path& project_root,
                                    std::vector<ProjectDiagnostic>& diags,
                                    TemplateInfo& out) {
    const std::string file = meta_path.string();
    out.metadata_path = file;
    out.metadata = j;
    bool ok = true;
    auto err = [&](const std::string& msg) {
        add_diag(diags, "error", "project.template.invalid", msg, "", "", file);
        ok = false;
    };
    if (!j.is_object()) {
        err("template metadata must be a JSON object");
        return false;
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!kTemplateKeys.count(it.key())) {
            add_diag(diags, "error", "project.template.invalid",
                     "unknown template metadata field '" + it.key() + "'", "", "", file);
            ok = false;
        }
    }
    for (const char* req : {"schema", "name", "version", "title", "category",
                            "implementation", "entry", "params", "outputs", "examples"}) {
        if (!j.contains(req)) {
            err(std::string("template metadata is missing required field '") + req + "'");
        }
    }
    if (j.contains("schema") && j["schema"] != "pml.template/1") {
        err("template metadata schema must be 'pml.template/1'");
    }
    if (j.contains("name")) {
        if (!j["name"].is_string() || !is_valid_template_name(j["name"].get<std::string>())) {
            err("template name must be namespaced lowercase (e.g. 'icon.item')");
        } else {
            out.name = j["name"].get<std::string>();
        }
    }
    if (j.contains("version")) {
        if (!j["version"].is_string() || !parse_semver(j["version"].get<std::string>())) {
            err("template version must be semver");
        } else {
            out.version = j["version"].get<std::string>();
        }
    }
    if (j.contains("title")) {
        if (!j["title"].is_string() || j["title"].get<std::string>().empty()) {
            err("template title must be a non-empty string");
        } else {
            out.title = j["title"].get<std::string>();
        }
    }
    if (j.contains("description")) {
        if (!j["description"].is_string()) err("template description must be a string");
        else out.description = j["description"].get<std::string>();
    }
    if (j.contains("category")) {
        if (!j["category"].is_string() ||
            !kCategories.count(j["category"].get<std::string>())) {
            err("template category must be one of icon/prop/tile/ui/character/vfx/background/other");
        } else {
            out.category = j["category"].get<std::string>();
        }
    }
    if (j.contains("tags")) {
        if (!j["tags"].is_array()) {
            err("template tags must be an array");
        } else {
            std::set<std::string> seen;
            for (const auto& t : j["tags"]) {
                if (!t.is_string() || t.get<std::string>().empty()) {
                    err("template tags must be non-empty strings");
                } else if (!seen.insert(t.get<std::string>()).second) {
                    err("template tags must be unique");
                } else {
                    out.tags.push_back(t.get<std::string>());
                }
            }
        }
    }
    if (j.contains("implementation")) {
        if (!j["implementation"].is_string() || j["implementation"].get<std::string>().empty() ||
            !is_safe_rel_path(j["implementation"].get<std::string>())) {
            err("template implementation must be a relative path");
        } else {
            out.implementation_rel = j["implementation"].get<std::string>();
        }
    }
    if (j.contains("entry")) {
        static const std::regex re(R"(^[^\s()]+$)");
        if (!j["entry"].is_string() || !std::regex_match(j["entry"].get<std::string>(), re)) {
            err("template entry must be a procedure name");
        } else {
            out.entry = j["entry"].get<std::string>();
        }
    }
    if (j.contains("defaults")) {
        const json& d = j["defaults"];
        if (!d.is_object()) {
            err("template defaults must be an object");
        } else {
            out.defaults = d;
            for (auto it = d.begin(); it != d.end(); ++it) {
                const std::string& k = it.key();
                if (k == "size" && !is_size_pair(it.value())) err("template defaults.size must be [w,h]");
                else if (k == "padding" && (!it.value().is_number_integer() ||
                                            it.value().get<int64_t>() < 0 ||
                                            it.value().get<int64_t>() > 256))
                    err("template defaults.padding must be an integer in [0, 256]");
                else if (k == "pivot" && !is_unit_point(it.value())) err("template defaults.pivot must be a unit point");
                else if (k == "seed" && (!it.value().is_number_integer() || it.value().get<int64_t>() < 0))
                    err("template defaults.seed must be an integer >= 0");
                else if (k == "fps" && (!it.value().is_number() || it.value().get<double>() <= 0))
                    err("template defaults.fps must be > 0");
                else if (k == "background" && (!it.value().is_string() || !is_hex_color(it.value().get<std::string>())))
                    err("template defaults.background must be a hex color");
                else if (k != "size" && k != "padding" && k != "pivot" && k != "seed" &&
                         k != "fps" && k != "background")
                    err("unknown template defaults field '" + k + "'");
            }
        }
    }
    if (j.contains("params")) {
        const json& p = j["params"];
        if (!p.is_object()) {
            err("template params must be an object");
        } else {
            if (!p.contains("type") || p["type"] != "object") err("template params.type must be 'object'");
            if (!p.contains("properties") || !p["properties"].is_object()) {
                err("template params.properties must be an object");
            } else {
                out.properties = p["properties"];
                for (auto it = out.properties.begin(); it != out.properties.end(); ++it) {
                    validate_param_schema(it.key(), it.value(), diags, file, out.name);
                }
            }
            if (p.contains("required")) {
                if (!p["required"].is_array()) {
                    err("template params.required must be an array");
                } else {
                    std::set<std::string> seen;
                    for (const auto& r : p["required"]) {
                        if (!r.is_string() || r.get<std::string>().empty()) {
                            err("template params.required entries must be strings");
                        } else if (!seen.insert(r.get<std::string>()).second) {
                            err("template params.required entries must be unique");
                        } else {
                            out.required_params.push_back(r.get<std::string>());
                            if (out.properties.is_object() && !out.properties.contains(r.get<std::string>())) {
                                add_diag(diags, "error", "project.template.invalid",
                                         "required param '" + r.get<std::string>() +
                                         "' is not declared in params.properties", "", out.name, file);
                                ok = false;
                            }
                        }
                    }
                }
            }
            if (p.contains("additionalProperties")) {
                if (!p["additionalProperties"].is_boolean()) {
                    err("template params.additionalProperties must be boolean");
                } else {
                    out.additional_properties = p["additionalProperties"].get<bool>();
                }
            }
            // Validate defaults against their own schema.
            if (out.properties.is_object()) {
                for (auto it = out.properties.begin(); it != out.properties.end(); ++it) {
                    if (it.value().is_object() && it.value().contains("default")) {
                        const json& def = it.value()["default"];
                        std::string reason;
                        // Re-use a light type check; full checks happen per asset.
                        const std::string type = it.value().value("type", "");
                        auto matches = [&](const std::string& t) {
                            if (t == "string") return def.is_string();
                            if (t == "boolean") return def.is_boolean();
                            if (t == "integer") return def.is_number_integer();
                            if (t == "number") return def.is_number();
                            if (t == "array") return def.is_array();
                            if (t == "object") return def.is_object();
                            return true;
                        };
                        if (!type.empty() && !matches(type)) {
                            err("param '" + it.key() + "' default does not match its type");
                        }
                    }
                }
            }
        }
    }
    if (j.contains("outputs")) {
        const json& o = j["outputs"];
        if (!o.is_object()) {
            err("template outputs must be an object");
        } else {
            out.outputs = o;
            for (auto it = o.begin(); it != o.end(); ++it) {
                const std::string& k = it.key();
                if (k == "kind") {
                    if (!it.value().is_string() ||
                        !kOutputKinds.count(it.value().get<std::string>())) {
                        err("template outputs.kind must be single/frames/states");
                    }
                } else if (k == "pivot") {
                    if (!is_unit_point(it.value())) err("template outputs.pivot must be a unit point");
                } else if (k == "pixelGrid") {
                    if (!it.value().is_number_integer() || it.value().get<int64_t>() < 1 ||
                        it.value().get<int64_t>() > 64)
                        err("template outputs.pixelGrid must be an integer in [1, 64]");
                } else if (k == "channels") {
                    if (!it.value().is_array()) {
                        err("template outputs.channels must be an array");
                    } else {
                        std::set<std::string> seen;
                        for (const auto& c : it.value()) {
                            const std::string cs = c.is_string() ? c.get<std::string>() : "";
                            if (cs != "rgba" && cs != "albedo" && cs != "specular" && cs != "normal") {
                                err("template outputs.channels entries must be rgba/albedo/specular/normal");
                            } else if (!seen.insert(cs).second) {
                                err("template outputs.channels entries must be unique");
                            }
                        }
                    }
                } else {
                    err("unknown template outputs field '" + k + "'");
                }
            }
            if (!o.contains("kind")) err("template outputs.kind is required");
        }
    }
    if (j.contains("constraints")) {
        validate_template_constraints(j["constraints"], diags, file, out.name);
    }
    if (j.contains("examples")) {
        const json& ex = j["examples"];
        if (!ex.is_array() || ex.empty()) {
            err("template examples must be a non-empty array");
        } else {
            for (std::size_t i = 0; i < ex.size(); ++i) {
                const json& e = ex[i];
                if (!e.is_object()) {
                    err("template examples entries must be objects");
                    continue;
                }
                for (auto it = e.begin(); it != e.end(); ++it) {
                    if (it.key() != "title" && it.key() != "description" && it.key() != "params") {
                        err("unknown field '" + it.key() + "' in template example");
                    }
                }
                if (!e.contains("title") || !e["title"].is_string() ||
                    e["title"].get<std::string>().empty()) {
                    err("template example title must be a non-empty string");
                }
                if (!e.contains("params") || !e["params"].is_object()) {
                    err("template example params must be an object");
                }
                if (e.contains("description") && !e["description"].is_string()) {
                    err("template example description must be a string");
                }
            }
        }
    }
    if (j.contains("preview") &&
        (!j["preview"].is_string() || j["preview"].get<std::string>().empty())) {
        err("template preview must be a non-empty string");
    }
    if (j.contains("extensions") && !j["extensions"].is_object()) {
        err("template extensions must be an object");
    }

    // Resolve implementation path relative to metadata dir, then project root.
    if (!out.implementation_rel.empty()) {
        fs::path cand = meta_path.parent_path() / out.implementation_rel;
        std::error_code ec;
        if (!fs::exists(cand, ec)) {
            fs::path alt = project_root / out.implementation_rel;
            if (fs::exists(alt, ec)) cand = alt;
        }
        if (!fs::exists(cand, ec)) {
            add_diag(diags, "error", "project.template.missing",
                     "template '" + out.name + "' implementation file not found: " +
                     out.implementation_rel,
                     "Create the PML implementation file or fix the 'implementation' path",
                     out.name, file);
            ok = false;
        } else {
            out.implementation_path = fs::weakly_canonical(cand, ec).string();
            if (out.implementation_path.empty()) out.implementation_path = cand.string();
        }
    }
    return ok;
}

namespace {

/**
 * @brief Directory holding the running executable, or empty when unknown.
 *
 * Used to locate a stdlib tree shipped next to a packaged binary, so the
 * binary stays relocatable instead of depending on the build-time source path.
 */
fs::path executable_dir() {
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD n = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) {
        return {};
    }
    buf.resize(n);
    return fs::path(buf).parent_path();
#else
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (ec || self.empty()) {
        return {};
    }
    return self.parent_path();
#endif
}

}  // namespace

fs::path stdlib_assets_dir() {
    if (const char* env = std::getenv("PML_STDLIB_DIR")) {
        if (*env) return fs::path(env) / "assets";
    }
    // A stdlib tree shipped beside the executable takes precedence over the
    // build-time path: the VSCode extension bundles pml-bin/pml.exe together
    // with pml-bin/stdlib, which must work on machines without the source tree.
    const fs::path exe_dir = executable_dir();
    if (!exe_dir.empty()) {
        static const char* kRelCandidates[] = {
            "stdlib/assets",       // <exe dir>/stdlib/assets
            "../stdlib/assets",    // repo layout: build/.../Release/pml.exe
            "../../stdlib/assets", // one level deeper build layout
        };
        for (const char* rel : kRelCandidates) {
            std::error_code ec;
            const fs::path cand = exe_dir / rel;
            if (!fs::is_directory(cand, ec)) continue;
            const fs::path norm = fs::weakly_canonical(cand, ec);
            return ec || norm.empty() ? cand : norm;
        }
    }
#ifdef PML_STDLIB_DIR
    return fs::path(PML_STDLIB_DIR) / "assets";
#else
    return fs::current_path() / "stdlib" / "assets";
#endif
}

// ==========================================================================================================================================================================================================================================═
// Params resolution / validation
// ==========================================================================================================================================================================================================================================═

static bool json_type_matches(const json& v, const std::string& type) {
    if (type == "string") return v.is_string();
    if (type == "boolean") return v.is_boolean();
    if (type == "integer") return v.is_number_integer();
    if (type == "number") return v.is_number();
    if (type == "array") return v.is_array();
    if (type == "object") return v.is_object();
    return true;
}

static std::string json_type_name(const json& v) {
    if (v.is_string()) return "string";
    if (v.is_boolean()) return "boolean";
    if (v.is_number_integer()) return "integer";
    if (v.is_number()) return "number";
    if (v.is_array()) return "array";
    if (v.is_object()) return "object";
    if (v.is_null()) return "null";
    return "unknown";
}

static void validate_param_value(const std::string& name, const json& value, const json& spec,
                                 const std::string& display, const std::string& file,
                                 std::vector<ProjectDiagnostic>& diags) {
    const std::string type = spec.value("type", "");
    if (!type.empty() && !json_type_matches(value, type)) {
        add_diag(diags, "error", "project.param.invalid",
                 "parameter '" + name + "' for asset '" + display + "' expects " + type +
                 ", got " + json_type_name(value), "", display, file);
        return;
    }
    if (spec.contains("enum") && spec["enum"].is_array()) {
        bool found = false;
        for (const auto& e : spec["enum"]) {
            if (e == value) { found = true; break; }
        }
        if (!found) {
            add_diag(diags, "error", "project.param.invalid",
                     "parameter '" + name + "' for asset '" + display +
                     "' is not one of the allowed enum values",
                     "Allowed: " + spec["enum"].dump(), display, file);
            return;
        }
    }
    if (value.is_number()) {
        const double d = value.get<double>();
        if (spec.contains("minimum") && d < spec["minimum"].get<double>()) {
            add_diag(diags, "error", "project.param.invalid",
                     "parameter '" + name + "' for asset '" + display + "' is below minimum " +
                     std::to_string(spec["minimum"].get<double>()), "", display, file);
        }
        if (spec.contains("maximum") && d > spec["maximum"].get<double>()) {
            add_diag(diags, "error", "project.param.invalid",
                     "parameter '" + name + "' for asset '" + display + "' exceeds maximum " +
                     std::to_string(spec["maximum"].get<double>()), "", display, file);
        }
    }
    if (value.is_array()) {
        const auto n = static_cast<int64_t>(value.size());
        if (spec.contains("minItems") && n < spec["minItems"].get<int64_t>()) {
            add_diag(diags, "error", "project.param.invalid",
                     "parameter '" + name + "' for asset '" + display + "' needs at least " +
                     std::to_string(spec["minItems"].get<int64_t>()) + " items", "", display, file);
        }
        if (spec.contains("maxItems") && n > spec["maxItems"].get<int64_t>()) {
            add_diag(diags, "error", "project.param.invalid",
                     "parameter '" + name + "' for asset '" + display + "' allows at most " +
                     std::to_string(spec["maxItems"].get<int64_t>()) + " items", "", display, file);
        }
    }
}

static json resolve_params(const TemplateInfo& tmpl, const json& provided,
                           const std::string& display, const std::string& file,
                           std::vector<ProjectDiagnostic>& diags, bool& ok) {
    json resolved = json::object();
    if (provided.is_object()) {
        for (auto it = provided.begin(); it != provided.end(); ++it) {
            const bool declared = tmpl.properties.is_object() && tmpl.properties.contains(it.key());
            if (!declared && !tmpl.additional_properties) {
                add_diag(diags, "warning", "project.param.unknown",
                         "unknown parameter '" + it.key() + "' for asset '" + display +
                         "' (template '" + tmpl.name + "')",
                         "Declare the parameter in the template or remove it from the asset",
                         display, file);
                continue;
            }
            if (declared) {
                validate_param_value(it.key(), it.value(), tmpl.properties[it.key()], display, file, diags);
            }
            resolved[it.key()] = it.value();
        }
    }
    // Defaults for absent properties.
    if (tmpl.properties.is_object()) {
        for (auto it = tmpl.properties.begin(); it != tmpl.properties.end(); ++it) {
            if (!resolved.contains(it.key()) && it.value().is_object() &&
                it.value().contains("default")) {
                resolved[it.key()] = it.value()["default"];
            }
        }
    }
    // Required check after defaults.
    for (const auto& r : tmpl.required_params) {
        if (!resolved.contains(r)) {
            add_diag(diags, "error", "project.param.missing",
                     "asset '" + display + "' is missing required parameter '" + r +
                     "' for template '" + tmpl.name + "'", "", display, file);
            ok = false;
        }
    }
    return resolved;
}

// ==========================================================================================================================================================================================================================================═
// Project manifest loading
// ==========================================================================================================================================================================================================================================═

static bool load_template_file(const fs::path& meta_path, const fs::path& root,
                               std::vector<ProjectDiagnostic>& diags,
                               std::map<std::string, std::shared_ptr<const TemplateInfo>>& out) {
    json j;
    std::string err;
    if (!pd::read_json_file(meta_path, j, err)) {
        add_diag(diags, "error", "project.template.invalid",
                 "cannot parse template metadata " + meta_path.filename().string() + ": " + err,
                 "", "", meta_path.string());
        return false;
    }
    auto info = std::make_shared<TemplateInfo>();
    const bool ok = parse_template_metadata(j, meta_path, root, diags, *info);
    if (!info->name.empty()) {
        if (out.count(info->name)) {
            add_diag(diags, "error", "project.template.duplicate",
                     "duplicate template name '" + info->name + "'", "", info->name,
                     meta_path.string());
            return false;
        }
        out[info->name] = info;
    }
    return ok && !info->name.empty();
}

static bool load_templates(const json& manifest, const fs::path& root,
                           std::vector<ProjectDiagnostic>& diags,
                           std::map<std::string, std::shared_ptr<const TemplateInfo>>& out) {
    bool ok = true;
    // Built-in templates.
    const fs::path builtin = stdlib_assets_dir();
    std::error_code ec;
    if (fs::is_directory(builtin, ec)) {
        std::vector<fs::path> files;
        for (const auto& entry : fs::directory_iterator(builtin, ec)) {
            if (!entry.is_regular_file()) continue;
            const std::string fname = entry.path().filename().string();
            if (fname.size() > 14 && fname.substr(fname.size() - 14) == ".template.json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) {
            if (!load_template_file(f, root, diags, out)) ok = false;
        }
    } else {
        add_diag(diags, "warning", "project.template.builtin-missing",
                 "built-in template directory not found: " + builtin.string(),
                 "Set PML_STDLIB_DIR to the PML stdlib directory if the tree was relocated");
    }
    if (manifest.contains("templates")) {
        if (!manifest["templates"].is_array()) {
            add_diag(diags, "error", "project.schema.invalid",
                     "manifest 'templates' must be an array", "", "", "pml.project.json");
            return false;
        }
        for (const auto& t : manifest["templates"]) {
            if (!t.is_string()) {
                add_diag(diags, "error", "project.schema.invalid",
                         "manifest 'templates' entries must be strings", "", "", "pml.project.json");
                ok = false;
                continue;
            }
            const std::string rel = t.get<std::string>();
            if (!is_safe_rel_path(rel)) {
                add_diag(diags, "error", "project.path.invalid",
                         "template path escapes project root: '" + rel + "'", "", "",
                         "pml.project.json");
                ok = false;
                continue;
            }
            const fs::path abs = root / rel;
            if (!fs::exists(abs, ec)) {
                add_diag(diags, "error", "project.template.missing",
                         "template path not found: '" + rel + "'", "", "", "pml.project.json");
                ok = false;
                continue;
            }
            if (fs::is_directory(abs, ec)) {
                std::vector<fs::path> files;
                for (const auto& entry : fs::directory_iterator(abs, ec)) {
                    if (!entry.is_regular_file()) continue;
                    const std::string fname = entry.path().filename().string();
                    if (fname.size() > 14 && fname.substr(fname.size() - 14) == ".template.json") {
                        files.push_back(entry.path());
                    }
                }
                std::sort(files.begin(), files.end());
                for (const auto& f : files) {
                    if (!load_template_file(f, root, diags, out)) ok = false;
                }
            } else if (!load_template_file(abs, root, diags, out)) {
                ok = false;
            }
        }
    }
    return ok;
}

static bool validate_collision_array(const json& arr, std::vector<CollisionBox>& out,
                                     const std::string& display, const std::string& file,
                                     std::vector<ProjectDiagnostic>& diags) {
    if (!arr.is_array()) {
        add_diag(diags, "error", "project.schema.invalid",
                 "asset '" + display + "' collision must be an array", "", display, file);
        return false;
    }
    bool ok = true;
    for (const auto& c : arr) {
        if (!c.is_object()) {
            add_diag(diags, "error", "project.schema.invalid",
                     "asset '" + display + "' collision entries must be objects", "", display, file);
            ok = false;
            continue;
        }
        for (auto it = c.begin(); it != c.end(); ++it) {
            if (it.key() != "name" && it.key() != "x" && it.key() != "y" &&
                it.key() != "w" && it.key() != "h") {
                add_diag(diags, "error", "project.schema.invalid",
                         "unknown collision field '" + it.key() + "' in asset '" + display + "'",
                         "", display, file);
                ok = false;
            }
        }
        CollisionBox box;
        if (c.contains("name")) {
            if (!c["name"].is_string()) {
                add_diag(diags, "error", "project.schema.invalid",
                         "collision name must be a string in asset '" + display + "'", "", display, file);
                ok = false;
            } else box.name = c["name"].get<std::string>();
        }
        const char* coords[] = {"x", "y", "w", "h"};
        for (const char* k : coords) {
            if (!c.contains(k) || !c[k].is_number()) {
                add_diag(diags, "error", "project.schema.invalid",
                         "collision field '" + std::string(k) + "' must be a number in asset '" +
                         display + "'", "", display, file);
                ok = false;
            }
        }
        if (!ok) continue;
        box.x = c["x"].get<double>();
        box.y = c["y"].get<double>();
        box.w = c["w"].get<double>();
        box.h = c["h"].get<double>();
        if (box.w <= 0 || box.h <= 0) {
            add_diag(diags, "error", "project.schema.invalid",
                     "collision box w/h must be > 0 in asset '" + display + "'", "", display, file);
            ok = false;
        } else {
            out.push_back(box);
        }
    }
    return ok;
}

static bool validate_string_array_unique(const json& arr, std::vector<std::string>& out,
                                         const std::string& what, const std::string& display,
                                         const std::string& file,
                                         std::vector<ProjectDiagnostic>& diags) {
    if (!arr.is_array()) {
        add_diag(diags, "error", "project.schema.invalid",
                 what + " must be an array for asset '" + display + "'", "", display, file);
        return false;
    }
    std::set<std::string> seen;
    bool ok = true;
    for (const auto& t : arr) {
        if (!t.is_string() || t.get<std::string>().empty()) {
            add_diag(diags, "error", "project.schema.invalid",
                     what + " entries must be non-empty strings for asset '" + display + "'",
                     "", display, file);
            ok = false;
        } else if (!seen.insert(t.get<std::string>()).second) {
            add_diag(diags, "error", "project.schema.invalid",
                     what + " entries must be unique for asset '" + display + "'",
                     "", display, file);
            ok = false;
        } else {
            out.push_back(t.get<std::string>());
        }
    }
    return ok;
}

static const std::set<std::string> kAssetKeys = {
    "id", "family", "description", "template", "source", "params", "style",
    "styleOverrides", "size", "seed", "pivot", "tags", "collision", "metadata",
    "output", "variants", "extensions"};
static const std::set<std::string> kVariantKeys = {
    "id", "description", "params", "style", "styleOverrides", "size", "seed",
    "pivot", "tags", "collision", "output", "metadata", "extensions"};

static bool load_project_impl(const std::string& manifest_arg,
                              std::vector<ProjectDiagnostic>& diags, LoadedProject& out) {
    fs::path mp(manifest_arg);
    std::error_code ec;
    if (mp.is_relative()) mp = fs::current_path(ec) / mp;
    mp = mp.lexically_normal();
    if (!fs::exists(mp, ec) || fs::is_directory(mp, ec)) {
        add_diag(diags, "error", "project.manifest.missing",
                 "project manifest not found: " + mp.string(),
                 "Pass the manifest path or run inside a project directory");
        out.has_contract_error = true;
        return false;
    }
    out.manifest_path = mp;
    out.root = mp.parent_path();
    json m;
    std::string perr;
    if (!pd::read_json_file(mp, m, perr)) {
        add_diag(diags, "error", "project.manifest.invalid",
                 "cannot parse project manifest: " + perr, "", "", mp.string());
        out.has_contract_error = true;
        return false;
    }
    out.manifest = m;
    const std::string mfile = mp.filename().string();
    bool ok = true;
    auto schema_err = [&](const std::string& msg, const std::string& hint = {}) {
        add_diag(diags, "error", "project.schema.invalid", msg, hint, "", mfile);
        out.has_contract_error = true;
        ok = false;
    };
    if (!m.is_object()) {
        schema_err("project manifest must be a JSON object");
        return false;
    }
    static const std::set<std::string> top_keys = {
        "schema", "name", "description", "version", "style", "templates", "out",
        "exports", "defaults", "assets", "sheets", "limits", "extensions"};
    for (auto it = m.begin(); it != m.end(); ++it) {
        if (!top_keys.count(it.key())) {
            schema_err("unknown top-level field '" + it.key() + "' in project manifest");
        }
    }
    for (const char* req : {"schema", "name", "style", "assets"}) {
        if (!m.contains(req)) schema_err(std::string("project manifest is missing required field '") + req + "'");
    }
    if (m.contains("schema") && m["schema"] != "pml.project/1") {
        schema_err("project manifest schema must be 'pml.project/1'");
    }
    if (m.contains("name")) {
        if (!m["name"].is_string() || !is_valid_project_name(m["name"].get<std::string>())) {
            schema_err("project name must match ^[A-Za-z0-9][A-Za-z0-9._-]*$");
        } else out.name = m["name"].get<std::string>();
    }
    if (m.contains("description") && !m["description"].is_string()) {
        schema_err("project description must be a string");
    }
    if (m.contains("version") && (!m["version"].is_string() || !parse_semver(m["version"].get<std::string>()))) {
        schema_err("project version must be semver");
    }
    // out directory
    std::string out_rel = "dist/assets";
    if (m.contains("out")) {
        if (!m["out"].is_string() || !is_safe_rel_path(m["out"].get<std::string>())) {
            schema_err("project out must be a relative path inside the project root");
        } else out_rel = m["out"].get<std::string>();
    }
    out.out_dir = (out.root / out_rel).lexically_normal();
    // exports
    out.exports = {"png", "atlas", "contact-sheet"};
    if (m.contains("exports")) {
        if (!m["exports"].is_array()) {
            schema_err("project exports must be an array");
        } else {
            out.exports.clear();
            std::set<std::string> seen;
            const std::set<std::string> allowed = {"png", "aseprite", "atlas", "contact-sheet",
                                                   "godot", "texturepacker"};
            for (const auto& e : m["exports"]) {
                const std::string s = e.is_string() ? e.get<std::string>() : "";
                if (!allowed.count(s)) {
                    schema_err("exports entries must be png/aseprite/atlas/contact-sheet/"
                               "godot/texturepacker");
                } else if (!seen.insert(s).second) {
                    schema_err("exports entries must be unique");
                } else {
                    out.exports.push_back(s);
                }
            }
        }
    }
    // limits: guard rails for generated batches (0 disables a check)
    if (m.contains("limits")) {
        const json& l = m["limits"];
        if (!l.is_object()) {
            schema_err("project limits must be an object");
        } else {
            for (auto it = l.begin(); it != l.end(); ++it) {
                const std::string& k = it.key();
                const json& v = it.value();
                if (!v.is_number_integer() || v.get<int64_t>() < 0) {
                    schema_err("limits." + k + " must be an integer >= 0");
                    continue;
                }
                const int64_t n = v.get<int64_t>();
                if (k == "maxAssets") {
                    out.limit_max_assets = static_cast<int>(std::min<int64_t>(n, 1'000'000));
                } else if (k == "maxPixels") {
                    out.limit_max_pixels = n;
                } else if (k == "maxFrames") {
                    out.limit_max_frames = static_cast<int>(std::min<int64_t>(n, 1'000'000));
                } else {
                    schema_err("unknown limits field '" + k + "'");
                }
            }
        }
    }
    // defaults
    if (m.contains("defaults")) {
        const json& d = m["defaults"];
        if (!d.is_object()) {
            schema_err("project defaults must be an object");
        } else {
            for (auto it = d.begin(); it != d.end(); ++it) {
                const std::string& k = it.key();
                const json& v = it.value();
                if (k == "seed") {
                    if (!v.is_number_integer() || v.get<int64_t>() < 0) schema_err("defaults.seed must be an integer >= 0");
                } else if (k == "padding") {
                    if (!v.is_number_integer() || v.get<int64_t>() < 0 || v.get<int64_t>() > 256)
                        schema_err("defaults.padding must be an integer in [0, 256]");
                    else out.default_padding = static_cast<int>(v.get<int64_t>());
                } else if (k == "size") {
                    if (!is_size_pair(v)) schema_err("defaults.size must be [w, h] integers in [1, 16384]");
                } else if (k == "pivot") {
                    if (!is_unit_point(v)) schema_err("defaults.pivot must be a unit point [x, y]");
                } else {
                    schema_err("unknown defaults field '" + k + "'");
                }
            }
        }
    }

    // ---- Style packs (validated through the M1 StyleRegistry) ----
    std::vector<std::string> style_rels;
    if (m.contains("style")) {
        if (!m["style"].is_array() || m["style"].empty()) {
            schema_err("project style must be a non-empty array of style pack paths");
        } else {
            for (const auto& s : m["style"]) {
                if (!s.is_string() || !is_safe_rel_path(s.get<std::string>())) {
                    schema_err("project style entries must be relative paths inside the project root");
                    continue;
                }
                style_rels.push_back(s.get<std::string>());
                out.style_abs_paths.push_back((out.root / s.get<std::string>()).lexically_normal().string());
            }
        }
    }

    // ---- Templates ----
    load_templates(m, out.root, diags, out.templates);

    // Scratch context for style validation.
    PMLContext scratch;
    scratch.reset();
    PMLContextScope scope(scratch);
    bool styles_loaded = false;
    for (std::size_t i = 0; i < style_rels.size(); ++i) {
        const fs::path abs = out.root / style_rels[i];
        const std::string rel = style_rels[i];
        if (!fs::exists(abs, ec)) {
            add_diag(diags, "error", "project.style.missing",
                     "style pack not found: '" + rel + "'", "", "", rel);
            continue;
        }
        auto res = scratch.styles->load_style_pack_file(abs.string());
        if (!res) {
            const std::string code = normalize_code(res.error().message, "style.schema.invalid");
            add_diag(diags, "error", code, res.error().message,
                     res.error().repair_hint.value_or(""), "", rel);
            continue;
        }
        out.style_names.push_back(*res);
        styles_loaded = true;
    }
    if (!out.style_names.empty()) out.default_style = out.style_names.back();

    // ---- Assets ----
    struct AssetRecord {
        json raw;
        std::string id;
        std::string family;
        bool has_template = false;
        bool has_source = false;
        std::string template_name;
        std::string source_rel;
        json params = json::object();
        bool has_style = false;
        std::string style_name;
        json style_overrides = json::object();
        bool has_size = false;
        json size;
        bool has_seed = false;
        std::int64_t seed = 1;
        bool has_pivot = false;
        json pivot;
        bool has_tags = false;
        std::vector<std::string> tags;
        bool has_collision = false;
        std::vector<CollisionBox> collision;
        json metadata = json::object();
        bool has_output = false;
        std::string output;
        json variants = json::array();
        std::string file;
    };
    std::vector<AssetRecord> records;
    std::set<std::string> seen_asset_ids;
    std::set<std::string> seen_display_ids;

    if (m.contains("assets")) {
        if (!m["assets"].is_array() || m["assets"].empty()) {
            schema_err("project assets must be a non-empty array");
        } else {
            for (std::size_t ai = 0; ai < m["assets"].size(); ++ai) {
                const json& a = m["assets"][ai];
                const std::string a_file = mfile + "#assets[" + std::to_string(ai) + "]";
                if (!a.is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "asset entry must be an object", "", "", a_file);
                    out.has_contract_error = true;
                    ok = false;
                    continue;
                }
                AssetRecord rec;
                rec.raw = a;
                rec.file = a_file;
                for (auto it = a.begin(); it != a.end(); ++it) {
                    if (!kAssetKeys.count(it.key())) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "unknown asset field '" + it.key() + "'", "", "", a_file);
                        out.has_contract_error = true;
                        ok = false;
                    }
                }
                if (!a.contains("id") || !a["id"].is_string() ||
                    !is_valid_asset_id(a["id"].get<std::string>())) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "asset id is missing or invalid (must match assetId pattern)", "", "", a_file);
                    out.has_contract_error = true;
                    ok = false;
                    continue;
                }
                rec.id = a["id"].get<std::string>();
                if (!seen_asset_ids.insert(rec.id).second) {
                    add_diag(diags, "error", "project.asset.duplicate",
                             "duplicate asset id '" + rec.id + "'", "", rec.id, a_file);
                    ok = false;
                }
                rec.family = rec.id.substr(0, rec.id.find('/'));
                if (a.contains("family")) {
                    static const std::regex fam_re(R"(^[a-z][a-z0-9_-]*$)");
                    if (!a["family"].is_string() ||
                        !std::regex_match(a["family"].get<std::string>(), fam_re)) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset family is invalid for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else rec.family = a["family"].get<std::string>();
                }
                if (a.contains("description") && !a["description"].is_string()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "asset description must be a string for '" + rec.id + "'", "", rec.id, a_file);
                    ok = false;
                }
                rec.has_template = a.contains("template");
                rec.has_source = a.contains("source");
                if (rec.has_template == rec.has_source) {
                    add_diag(diags, "error", "project.asset.template-or-source",
                             "asset '" + rec.id + "' must specify exactly one of 'template' or 'source'",
                             "", rec.id, a_file);
                    ok = false;
                }
                if (rec.has_template) {
                    if (!a["template"].is_string() ||
                        !is_valid_template_name(a["template"].get<std::string>())) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset template name is invalid for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else {
                        rec.template_name = a["template"].get<std::string>();
                    }
                }
                if (rec.has_source) {
                    if (!a["source"].is_string() || !is_safe_rel_path(a["source"].get<std::string>())) {
                        add_diag(diags, "error", "project.path.invalid",
                                 "asset source must be a relative path inside the project for '" +
                                 rec.id + "'", "", rec.id, a_file);
                        out.has_contract_error = true;
                        ok = false;
                    } else {
                        rec.source_rel = a["source"].get<std::string>();
                    }
                }
                if (a.contains("params")) {
                    if (!a["params"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset params must be an object for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else rec.params = a["params"];
                }
                if (a.contains("style")) {
                    if (!a["style"].is_string() || a["style"].get<std::string>().empty()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset style must be a non-empty string for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else {
                        rec.has_style = true;
                        rec.style_name = a["style"].get<std::string>();
                    }
                }
                if (a.contains("styleOverrides")) {
                    if (!a["styleOverrides"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset styleOverrides must be an object for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else rec.style_overrides = a["styleOverrides"];
                }
                if (a.contains("size")) {
                    if (!is_size_pair(a["size"])) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset size must be [w, h] integers in [1, 16384] for '" + rec.id + "'",
                                 "", rec.id, a_file);
                        ok = false;
                    } else {
                        rec.has_size = true;
                        rec.size = a["size"];
                    }
                }
                if (a.contains("seed")) {
                    if (!a["seed"].is_number_integer() || a["seed"].get<int64_t>() < 0) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset seed must be an integer >= 0 for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else {
                        rec.has_seed = true;
                        rec.seed = a["seed"].get<int64_t>();
                    }
                }
                if (a.contains("pivot")) {
                    if (!is_unit_point(a["pivot"])) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset pivot must be a unit point [x, y] for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else {
                        rec.has_pivot = true;
                        rec.pivot = a["pivot"];
                    }
                }
                if (a.contains("tags")) {
                    rec.has_tags = true;
                    validate_string_array_unique(a["tags"], rec.tags, "asset tags", rec.id, a_file, diags);
                }
                if (a.contains("collision")) {
                    rec.has_collision = true;
                    validate_collision_array(a["collision"], rec.collision, rec.id, a_file, diags);
                }
                if (a.contains("metadata")) {
                    if (!a["metadata"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset metadata must be an object for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else rec.metadata = a["metadata"];
                }
                if (a.contains("output")) {
                    if (!a["output"].is_string() || !is_safe_output_path(a["output"].get<std::string>())) {
                        add_diag(diags, "error", "project.path.invalid",
                                 "asset output must be a safe relative path for '" + rec.id + "'", "", rec.id, a_file);
                        out.has_contract_error = true;
                        ok = false;
                    } else {
                        rec.has_output = true;
                        rec.output = a["output"].get<std::string>();
                    }
                }
                if (a.contains("extensions") && !a["extensions"].is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "asset extensions must be an object for '" + rec.id + "'", "", rec.id, a_file);
                    ok = false;
                }
                if (a.contains("variants")) {
                    if (!a["variants"].is_array() || a["variants"].empty()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "asset variants must be a non-empty array for '" + rec.id + "'", "", rec.id, a_file);
                        ok = false;
                    } else rec.variants = a["variants"];
                }
                records.push_back(std::move(rec));
            }
        }
    }

    // ---- Resolve jobs ----
    for (std::size_t ai = 0; ai < records.size(); ++ai) {
        const AssetRecord& rec = records[ai];
        // Common resolution helper for a scope (asset or variant).
        struct Scope {
            const json* params;
            bool has_style = false;
            std::string style;
            json overrides = json::object();
            bool has_size = false;
            json size;
            bool has_seed = false;
            std::int64_t seed = 1;
            bool has_pivot = false;
            json pivot;
            bool has_tags = false;
            std::vector<std::string> tags;
            bool has_collision = false;
            std::vector<CollisionBox> collision;
            json metadata = json::object();
            bool has_output = false;
            std::string output;
        };
        Scope asset_scope;
        asset_scope.params = &rec.params;
        asset_scope.has_style = rec.has_style;
        asset_scope.style = rec.style_name;
        asset_scope.overrides = rec.style_overrides;
        asset_scope.has_size = rec.has_size;
        asset_scope.size = rec.size;
        asset_scope.has_seed = rec.has_seed;
        asset_scope.seed = rec.seed;
        asset_scope.has_pivot = rec.has_pivot;
        asset_scope.pivot = rec.pivot;
        asset_scope.has_tags = rec.has_tags;
        asset_scope.tags = rec.tags;
        asset_scope.has_collision = rec.has_collision;
        asset_scope.collision = rec.collision;
        asset_scope.metadata = rec.metadata;
        asset_scope.has_output = rec.has_output;
        asset_scope.output = rec.output;

        struct VariantScope {
            std::string id;
            std::string file;
            json params = json::object();
            bool has_style = false;
            std::string style;
            json overrides = json::object();
            bool has_size = false;
            json size;
            bool has_seed = false;
            std::int64_t seed = 1;
            bool has_pivot = false;
            json pivot;
            bool has_tags = false;
            std::vector<std::string> tags;
            bool has_collision = false;
            std::vector<CollisionBox> collision;
            json metadata = json::object();
            bool has_output = false;
            std::string output;
        };
        std::vector<VariantScope> variants;
        if (rec.variants.empty()) {
            variants.push_back(VariantScope{});
        } else {
            std::set<std::string> seen_variants;
            for (std::size_t vi = 0; vi < rec.variants.size(); ++vi) {
                const json& v = rec.variants[vi];
                const std::string vf = mfile + "#assets[" + std::to_string(ai) + "].variants[" +
                                       std::to_string(vi) + "]";
                if (!v.is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "variant must be an object for asset '" + rec.id + "'", "", rec.id, vf);
                    ok = false;
                    continue;
                }
                VariantScope vs;
                vs.file = vf;
                bool v_ok = true;
                for (auto it = v.begin(); it != v.end(); ++it) {
                    if (!kVariantKeys.count(it.key())) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "unknown variant field '" + it.key() + "' in asset '" + rec.id + "'",
                                 "", rec.id, vf);
                        ok = false;
                        v_ok = false;
                    }
                }
                if (!v.contains("id") || !v["id"].is_string() ||
                    !is_valid_variant_id(v["id"].get<std::string>())) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "variant id is missing or invalid in asset '" + rec.id + "'", "", rec.id, vf);
                    ok = false;
                    v_ok = false;
                    continue;
                }
                vs.id = v["id"].get<std::string>();
                if (!seen_variants.insert(vs.id).second) {
                    add_diag(diags, "error", "project.asset.duplicate",
                             "duplicate variant id '" + vs.id + "' in asset '" + rec.id + "'",
                             "", rec.id, vf);
                    ok = false;
                    v_ok = false;
                }
                if (v.contains("description") && !v["description"].is_string()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "variant description must be a string in asset '" + rec.id + "'", "", rec.id, vf);
                    v_ok = false;
                }
                if (v.contains("params")) {
                    if (!v["params"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant params must be an object in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else vs.params = v["params"];
                }
                if (v.contains("style")) {
                    if (!v["style"].is_string() || v["style"].get<std::string>().empty()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant style must be a non-empty string in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else {
                        vs.has_style = true;
                        vs.style = v["style"].get<std::string>();
                    }
                }
                if (v.contains("styleOverrides")) {
                    if (!v["styleOverrides"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant styleOverrides must be an object in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else vs.overrides = v["styleOverrides"];
                }
                if (v.contains("size")) {
                    if (!is_size_pair(v["size"])) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant size must be [w, h] integers in [1, 16384] in asset '" + rec.id + "'",
                                 "", rec.id, vf);
                        v_ok = false;
                    } else {
                        vs.has_size = true;
                        vs.size = v["size"];
                    }
                }
                if (v.contains("seed")) {
                    if (!v["seed"].is_number_integer() || v["seed"].get<int64_t>() < 0) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant seed must be an integer >= 0 in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else {
                        vs.has_seed = true;
                        vs.seed = v["seed"].get<int64_t>();
                    }
                }
                if (v.contains("pivot")) {
                    if (!is_unit_point(v["pivot"])) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant pivot must be a unit point [x, y] in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else {
                        vs.has_pivot = true;
                        vs.pivot = v["pivot"];
                    }
                }
                if (v.contains("tags")) {
                    vs.has_tags = true;
                    validate_string_array_unique(v["tags"], vs.tags, "variant tags", rec.id, vf, diags);
                }
                if (v.contains("collision")) {
                    vs.has_collision = true;
                    validate_collision_array(v["collision"], vs.collision, rec.id, vf, diags);
                }
                if (v.contains("metadata")) {
                    if (!v["metadata"].is_object()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "variant metadata must be an object in asset '" + rec.id + "'", "", rec.id, vf);
                        v_ok = false;
                    } else vs.metadata = v["metadata"];
                }
                if (v.contains("output")) {
                    if (!v["output"].is_string() || !is_safe_output_path(v["output"].get<std::string>())) {
                        add_diag(diags, "error", "project.path.invalid",
                                 "variant output must be a safe relative path in asset '" + rec.id + "'",
                                 "", rec.id, vf);
                        out.has_contract_error = true;
                        v_ok = false;
                    } else {
                        vs.has_output = true;
                        vs.output = v["output"].get<std::string>();
                    }
                }
                if (v.contains("extensions") && !v["extensions"].is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "variant extensions must be an object in asset '" + rec.id + "'", "", rec.id, vf);
                    v_ok = false;
                }
                if (v_ok) variants.push_back(std::move(vs));
                else ok = false;
            }
        }

        for (std::size_t vi = 0; vi < variants.size(); ++vi) {
            const VariantScope& vs = variants[vi];
            ResolvedJob job;
            job.id = rec.id;
            job.variant_id = vs.id;
            job.display_id = vs.id.empty() ? rec.id : rec.id + "__" + vs.id;
            job.family = rec.family;
            job.template_name = rec.template_name;
            job.source_rel = rec.source_rel;
            job.asset_index = static_cast<int>(ai);
            job.variant_index = static_cast<int>(vi);
            const std::string file = vs.file.empty() ? rec.file : vs.file;
            if (!seen_display_ids.insert(job.display_id).second) {
                add_diag(diags, "error", "project.asset.duplicate",
                         "duplicate effective asset id '" + job.display_id + "'", "", rec.id, file);
                ok = false;
            }

            // style + overrides (variant overrides asset)
            job.style_name = vs.has_style ? vs.style : asset_scope.has_style ? asset_scope.style
                                                                            : out.default_style;
            job.style_overrides = asset_scope.overrides;
            if (job.style_overrides.is_object()) {
                for (auto it = vs.overrides.begin(); it != vs.overrides.end(); ++it) {
                    job.style_overrides[it.key()] = it.value();
                }
            }

            // params: template defaults <- asset params <- variant params
            json merged_params = asset_scope.params ? *asset_scope.params : json::object();
            if (merged_params.is_object()) {
                for (auto it = vs.params.begin(); it != vs.params.end(); ++it) {
                    merged_params[it.key()] = it.value();
                }
            }
            bool job_ok = true;
            if (rec.has_template) {
                auto tit = out.templates.find(rec.template_name);
                if (tit == out.templates.end()) {
                    add_diag(diags, "error", "project.template.unknown",
                             "asset '" + job.display_id + "' references unknown template '" +
                             rec.template_name + "'",
                             "Check the template name or add its metadata via manifest.templates",
                             rec.id, file);
                    job_ok = false;
                } else {
                    job.tmpl = tit->second;
                    job.params = resolve_params(*tit->second, merged_params, job.display_id, file, diags, job_ok);
                }
            } else if (rec.has_source) {
                job.params = merged_params.is_object() ? merged_params : json::object();
                fs::path sp = out.root / rec.source_rel;
                std::error_code sec;
                if (!fs::exists(sp, sec)) {
                    add_diag(diags, "error", "project.source.missing",
                             "asset '" + job.display_id + "' source file not found: '" + rec.source_rel + "'",
                             "", rec.id, file);
                    job_ok = false;
                } else {
                    job.source_abs = fs::weakly_canonical(sp, sec).string();
                }
            }
            // style existence + effective pack validation
            if (!job.style_name.empty()) {
                if (!scratch.styles->has_style_pack(job.style_name)) {
                    add_diag(diags, "error", "style.pack.unknown",
                             "asset '" + job.display_id + "' references unknown style '" +
                             job.style_name + "'",
                             "Declare the style pack in manifest.style or use a loaded pack name",
                             rec.id, file);
                    job_ok = false;
                } else {
                    auto eff = scratch.styles->effective_style_pack(job.style_name, job.style_overrides);
                    if (!eff) {
                        const std::string code = normalize_code(eff.error().message, "style.schema.invalid");
                        add_diag(diags, "error", code, eff.error().message,
                                 eff.error().repair_hint.value_or(""), rec.id, file);
                        job_ok = false;
                    }
                }
            }

            // size: variant <- asset <- manifest defaults <- template defaults
            if (vs.has_size) {
                job.has_size = true;
                job.width = vs.size[0].get<int>();
                job.height = vs.size[1].get<int>();
            } else if (asset_scope.has_size) {
                job.has_size = true;
                job.width = asset_scope.size[0].get<int>();
                job.height = asset_scope.size[1].get<int>();
            } else if (m.contains("defaults") && m["defaults"].is_object() && m["defaults"].contains("size")) {
                job.has_size = true;
                job.width = m["defaults"]["size"][0].get<int>();
                job.height = m["defaults"]["size"][1].get<int>();
            } else if (job.tmpl && job.tmpl->defaults.contains("size")) {
                job.has_size = true;
                job.width = job.tmpl->defaults["size"][0].get<int>();
                job.height = job.tmpl->defaults["size"][1].get<int>();
            }
            if (!job.has_size && !rec.has_source) {
                add_diag(diags, "error", "project.asset.size-missing",
                         "asset '" + job.display_id + "' has no size",
                         "Set size on the asset/variant, manifest defaults, or template defaults",
                         rec.id, file);
                job_ok = false;
            }

            // pivot: variant <- asset <- manifest defaults <- template defaults <- outputs.pivot <- [0.5,0.5]
            job.pivot_explicit = vs.has_pivot || asset_scope.has_pivot;
            if (vs.has_pivot) {
                job.has_pivot = true;
                job.pivot_x = vs.pivot[0].get<double>();
                job.pivot_y = vs.pivot[1].get<double>();
            } else if (asset_scope.has_pivot) {
                job.has_pivot = true;
                job.pivot_x = asset_scope.pivot[0].get<double>();
                job.pivot_y = asset_scope.pivot[1].get<double>();
            } else if (m.contains("defaults") && m["defaults"].is_object() && m["defaults"].contains("pivot")) {
                job.has_pivot = true;
                job.pivot_x = m["defaults"]["pivot"][0].get<double>();
                job.pivot_y = m["defaults"]["pivot"][1].get<double>();
            } else if (job.tmpl && job.tmpl->defaults.contains("pivot")) {
                job.has_pivot = true;
                job.pivot_x = job.tmpl->defaults["pivot"][0].get<double>();
                job.pivot_y = job.tmpl->defaults["pivot"][1].get<double>();
            } else if (job.tmpl && job.tmpl->outputs.contains("pivot")) {
                job.has_pivot = true;
                job.pivot_x = job.tmpl->outputs["pivot"][0].get<double>();
                job.pivot_y = job.tmpl->outputs["pivot"][1].get<double>();
            } else {
                job.pivot_x = 0.5;
                job.pivot_y = 0.5;
            }

            // seed: variant <- asset <- manifest defaults <- template defaults <- 1
            job.seed_explicit = vs.has_seed || asset_scope.has_seed;
            if (vs.has_seed) job.seed = vs.seed;
            else if (asset_scope.has_seed) job.seed = asset_scope.seed;
            else if (m.contains("defaults") && m["defaults"].is_object() && m["defaults"].contains("seed"))
                job.seed = m["defaults"]["seed"].get<int64_t>();
            else if (job.tmpl && job.tmpl->defaults.contains("seed"))
                job.seed = job.tmpl->defaults["seed"].get<int64_t>();
            else job.seed = 1;

            // tags: variant explicit replaces asset explicit; combined with template tags at build
            if (vs.has_tags) {
                job.tags_explicit = true;
                job.explicit_tags = vs.tags;
            } else if (asset_scope.has_tags) {
                job.tags_explicit = true;
                job.explicit_tags = asset_scope.tags;
            }

            // collision: variant <- asset (empty explicit list allowed)
            if (vs.has_collision) {
                job.collision_explicit = true;
                job.explicit_collision = vs.collision;
            } else if (asset_scope.has_collision) {
                job.collision_explicit = true;
                job.explicit_collision = asset_scope.collision;
            }

            // output pattern: variant <- asset
            if (vs.has_output) {
                job.has_output_pattern = true;
                job.output_pattern = vs.output;
            } else if (asset_scope.has_output) {
                job.has_output_pattern = true;
                job.output_pattern = asset_scope.output;
            }
            if (rec.has_source && job.has_output_pattern) {
                add_diag(diags, "warning", "project.asset.output-ignored",
                         "asset '" + job.display_id + "' is a source asset; output pattern is ignored",
                         "Source assets write their own outputs via (render ...)", rec.id, file);
            }

            if (!job_ok) ok = false;
            out.jobs.push_back(std::move(job));
        }
    }

    // ---- Sheets ----
    if (m.contains("sheets")) {
        if (!m["sheets"].is_array()) {
            schema_err("project sheets must be an array");
        } else {
            std::set<std::string> seen_sheet_ids;
            std::set<std::string> seen_atlases;
            for (std::size_t si = 0; si < m["sheets"].size(); ++si) {
                const json& s = m["sheets"][si];
                const std::string sf = mfile + "#sheets[" + std::to_string(si) + "]";
                if (!s.is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "sheet entry must be an object", "", "", sf);
                    ok = false;
                    continue;
                }
                static const std::set<std::string> sheet_keys = {
                    "id", "include", "atlas", "meta", "cols", "padding", "fps", "extensions"};
                for (auto it = s.begin(); it != s.end(); ++it) {
                    if (!sheet_keys.count(it.key())) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "unknown sheet field '" + it.key() + "'", "", "", sf);
                        ok = false;
                    }
                }
                SheetSpec spec;
                spec.raw = s;
                if (!s.contains("id") || !s["id"].is_string() ||
                    !is_valid_resource_id(s["id"].get<std::string>())) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "sheet id is missing or invalid", "", "", sf);
                    ok = false;
                    continue;
                }
                spec.id = s["id"].get<std::string>();
                if (!seen_sheet_ids.insert(spec.id).second) {
                    add_diag(diags, "error", "project.sheet.duplicate",
                             "duplicate sheet id '" + spec.id + "'", "", "", sf);
                    ok = false;
                }
                if (!s.contains("include") || !s["include"].is_array() || s["include"].empty()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "sheet '" + spec.id + "' include must be a non-empty array", "", "", sf);
                    ok = false;
                } else {
                    for (const auto& inc : s["include"]) {
                        if (!inc.is_string() || inc.get<std::string>().empty()) {
                            add_diag(diags, "error", "project.schema.invalid",
                                     "sheet include entries must be non-empty strings", "", "", sf);
                            ok = false;
                        } else spec.include.push_back(inc.get<std::string>());
                    }
                }
                spec.atlas = spec.id;
                if (s.contains("atlas")) {
                    if (!s["atlas"].is_string() || !is_valid_resource_id(s["atlas"].get<std::string>())) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "sheet atlas must be a valid resource id", "", "", sf);
                        ok = false;
                    } else spec.atlas = s["atlas"].get<std::string>();
                }
                if (!seen_atlases.insert(spec.atlas).second) {
                    add_diag(diags, "error", "project.sheet.duplicate",
                             "duplicate sheet atlas base name '" + spec.atlas + "'", "", "", sf);
                    ok = false;
                }
                spec.meta = {"generic"};
                if (s.contains("meta")) {
                    if (!s["meta"].is_array()) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "sheet meta must be an array", "", "", sf);
                        ok = false;
                    } else {
                        spec.meta.clear();
                        std::set<std::string> seen;
                        for (const auto& e : s["meta"]) {
                            const std::string es = e.is_string() ? e.get<std::string>() : "";
                            if (es != "generic" && es != "aseprite") {
                                add_diag(diags, "error", "project.schema.invalid",
                                         "sheet meta entries must be generic/aseprite", "", "", sf);
                                ok = false;
                            } else if (!seen.insert(es).second) {
                                add_diag(diags, "error", "project.schema.invalid",
                                         "sheet meta entries must be unique", "", "", sf);
                                ok = false;
                            } else spec.meta.push_back(es);
                        }
                    }
                }
                if (s.contains("cols")) {
                    if (!s["cols"].is_number_integer() || s["cols"].get<int64_t>() < 1) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "sheet cols must be an integer >= 1", "", "", sf);
                        ok = false;
                    } else spec.cols = static_cast<int>(s["cols"].get<int64_t>());
                }
                if (s.contains("padding")) {
                    if (!s["padding"].is_number_integer() || s["padding"].get<int64_t>() < 0 ||
                        s["padding"].get<int64_t>() > 256) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "sheet padding must be an integer in [0, 256]", "", "", sf);
                        ok = false;
                    } else {
                        spec.padding = static_cast<int>(s["padding"].get<int64_t>());
                        spec.has_padding = true;
                    }
                }
                if (s.contains("fps")) {
                    if (!s["fps"].is_number() || s["fps"].get<double>() <= 0.0) {
                        add_diag(diags, "error", "project.schema.invalid",
                                 "sheet fps must be a number > 0", "", "", sf);
                        ok = false;
                    } else {
                        spec.fps = s["fps"].get<double>();
                        spec.has_fps = true;
                    }
                }
                if (s.contains("extensions") && !s["extensions"].is_object()) {
                    add_diag(diags, "error", "project.schema.invalid",
                             "sheet extensions must be an object", "", "", sf);
                    ok = false;
                }
                // Each include glob must match at least one asset id in the manifest.
                if (!spec.include.empty()) {
                    for (const auto& inc : spec.include) {
                        bool matched = false;
                        for (const auto& r : records) {
                            if (glob_match(inc, r.id)) { matched = true; break; }
                        }
                        if (!matched) {
                            add_diag(diags, "warning", "project.sheet.empty",
                                     "sheet '" + spec.id + "' include glob '" + inc +
                                     "' matches no assets", "", "", sf);
                        }
                    }
                }
                out.sheets.push_back(std::move(spec));
            }
        }
    }

    // ---- Quotas: keep generated batches bounded before anything renders ----
    if (ok) {
        for (const auto& j : out.jobs) {
            if (!j.has_output_pattern) continue;
            if (!is_safe_output_path(j.output_pattern) ||
                fs::path(j.output_pattern).is_absolute() ||
                j.output_pattern.rfind("../", 0) == 0) {
                add_diag(diags, "error", "project.path.invalid",
                         "asset '" + j.display_id + "' output pattern must stay inside the output directory: " +
                             j.output_pattern,
                         "Use a relative path such as icons/{id}.png", j.id, mfile);
            }
        }
        const bool unlimited_pixels = out.limit_max_pixels <= 0;
        std::int64_t total_pixels = 0;
        std::int64_t total_frames = 0;
        for (const auto& j : out.jobs) {
            total_pixels += static_cast<std::int64_t>(std::max(0, j.width)) *
                            static_cast<std::int64_t>(std::max(0, j.height));
            int frames = 1;
            if (j.tmpl && j.tmpl->outputs.contains("frames") && j.tmpl->outputs["frames"].is_number_integer()) {
                frames = std::max(1, j.tmpl->outputs["frames"].get<int>());
            }
            total_frames += frames;
        }
        auto quota = [&](const std::string& message, const std::string& hint) {
            add_diag(diags, "error", "project.quota.exceeded", message, hint);
        };
        if (out.limit_max_assets > 0 && static_cast<int>(out.jobs.size()) > out.limit_max_assets) {
            quota("project expands to " + std::to_string(out.jobs.size()) +
                      " assets, above limits.maxAssets (" + std::to_string(out.limit_max_assets) + ")",
                  "Narrow the asset list or raise limits.maxAssets in the manifest");
        }
        if (!unlimited_pixels && total_pixels > out.limit_max_pixels) {
            quota("project renders " + std::to_string(total_pixels) + " pixels per frame, above limits.maxPixels (" +
                      std::to_string(out.limit_max_pixels) + ")",
                  "Reduce asset sizes/variants or raise limits.maxPixels in the manifest");
        }
        if (out.limit_max_frames > 0 && total_frames > out.limit_max_frames) {
            quota("project expands to " + std::to_string(total_frames) + " frames, above limits.maxFrames (" +
                      std::to_string(out.limit_max_frames) + ")",
                  "Reduce variants/states or raise limits.maxFrames in the manifest");
        }
        if (has_errors(diags)) ok = false;
    }

    if (!ok) out.has_contract_error = out.has_contract_error || has_contract_errors(diags);
    return ok;
}

bool load_project(const std::string& manifest_arg,
                  std::vector<ProjectDiagnostic>& diags, LoadedProject& out) {
    const bool ok = load_project_impl(manifest_arg, diags, out);
    return ok && !has_errors(diags);
}

std::string effective_out_root(const LoadedProject& p, const std::string& override_dir) {
    if (override_dir.empty()) return p.out_dir.string();
    fs::path o(override_dir);
    if (o.is_relative()) o = p.root / o;
    return o.lexically_normal().string();
}

std::vector<const ResolvedJob*> filter_jobs(const LoadedProject& p, const std::string& filter) {
    std::vector<const ResolvedJob*> jobs;
    for (const auto& j : p.jobs) {
        if (filter.empty() || glob_match(filter, j.display_id) || glob_match(filter, j.id)) {
            jobs.push_back(&j);
        }
    }
    return jobs;
}

} // namespace project_detail

// ==========================================================================================================================================================================================================================================═
// Public API: diagnostics serialization
// ==========================================================================================================================================================================================================================================═

nlohmann::json ProjectDiagnostic::to_json() const {
    nlohmann::json j = nlohmann::json::object();
    j["severity"] = severity;
    j["code"] = code;
    if (!rule.empty()) j["rule"] = rule;
    j["message"] = message;
    if (!hint.empty()) j["hint"] = hint;
    if (!asset_id.empty()) j["assetId"] = asset_id;
    if (!file.empty()) j["file"] = file;
    if (line > 0) j["line"] = line;
    if (column > 0) j["column"] = column;
    return j;
}

// ==========================================================================================================================================================================================================================================═
// Public API: validate / describe / inspect / init
// ==========================================================================================================================================================================================================================================═

static nlohmann::json diagnostics_json(const std::vector<ProjectDiagnostic>& diags) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& d : diags) arr.push_back(d.to_json());
    return arr;
}

static void count_diags(const std::vector<ProjectDiagnostic>& diags, int& errors, int& warnings) {
    errors = warnings = 0;
    for (const auto& d : diags) {
        if (d.severity == "error") ++errors;
        else if (d.severity == "warning") ++warnings;
    }
}

bool project_validate(const std::string& manifest, const std::string& filter, bool strict,
                      nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    pd::load_project(manifest, diagnostics, p);
    if (!p.style_abs_paths.empty() && p.style_names.empty() && !pd::has_errors(diagnostics)) {
        // Should not happen, but keep the invariant explicit.
        pd::add_diag(diagnostics, "error", "project.style.missing", "no style packs were loaded");
    }
    const auto jobs = pd::filter_jobs(p, filter);
    if (!filter.empty() && jobs.empty() && !pd::has_errors(diagnostics)) {
        pd::add_diag(diagnostics, "error", "project.filter.empty",
                     "filter '" + filter + "' matched no assets", "", "", p.manifest_path.string());
        diagnostics.back().severity = "error";
    }
    int errors = 0, warnings = 0;
    count_diags(diagnostics, errors, warnings);
    const bool success = (errors == 0) && (!strict || warnings == 0);
    out = nlohmann::json::object();
    out["schema"] = "pml.validate/1";
    out["success"] = success;
    out["project"] = p.name;
    out["manifest"] = p.manifest_path.string();
    out["stylePacks"] = p.style_names;
    out["assetCount"] = p.jobs.size();
    out["filteredAssetCount"] = jobs.size();
    out["errors"] = errors;
    out["warnings"] = warnings;
    out["diagnostics"] = diagnostics_json(diagnostics);
    nlohmann::json groups = nlohmann::json::object();
    for (const auto& d : diagnostics) {
        groups[d.code].push_back(d.to_json());
    }
    out["groups"] = groups;
    return success;
}

bool project_describe(const std::string& manifest, const std::string& filter,
                      nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    const auto jobs = pd::filter_jobs(p, filter);
    nlohmann::json assets = nlohmann::json::array();
    for (const auto* j : jobs) {
        nlohmann::json a = nlohmann::json::object();
        a["id"] = j->id;
        if (!j->variant_id.empty()) a["variant"] = j->variant_id;
        a["family"] = j->family;
        if (!j->template_name.empty()) a["template"] = j->template_name;
        if (!j->source_rel.empty()) a["source"] = j->source_rel;
        a["style"] = j->style_name;
        a["seed"] = j->seed;
        if (j->has_size) a["size"] = nlohmann::json::array({j->width, j->height});
        a["pivot"] = nlohmann::json::array({j->pivot_x, j->pivot_y});
        a["params"] = j->params;
        assets.push_back(std::move(a));
    }
    nlohmann::json style_packs = nlohmann::json::array();
    for (const auto& n : p.style_names) style_packs.push_back(n);
    nlohmann::json sheets = nlohmann::json::array();
    for (const auto& s : p.sheets) {
        nlohmann::json sj = nlohmann::json::object();
        sj["id"] = s.id;
        sj["atlas"] = s.atlas;
        sj["include"] = s.include;
        sheets.push_back(std::move(sj));
    }
    int errors = 0, warnings = 0;
    count_diags(diagnostics, errors, warnings);
    out = nlohmann::json::object();
    out["schema"] = "pml.describe/1";
    out["success"] = loaded && errors == 0;
    out["project"] = p.name;
    out["manifest"] = p.manifest_path.string();
    out["root"] = p.root.string();
    out["out"] = p.out_dir.string();
    out["stylePacks"] = style_packs;
    out["defaultStyle"] = p.default_style;
    out["exports"] = p.exports;
    out["padding"] = p.default_padding;
    out["assetCount"] = p.jobs.size();
    out["assets"] = assets;
    out["sheets"] = sheets;
    out["errors"] = errors;
    out["warnings"] = warnings;
    out["diagnostics"] = diagnostics_json(diagnostics);
    return out["success"].get<bool>();
}

bool project_inspect(const std::string& manifest, const std::string& asset_id,
                     nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    out = nlohmann::json::object();
    out["schema"] = "pml.inspect/1";
    out["project"] = p.name;
    out["success"] = false;
    if (!loaded) {
        out["success"] = false;
        out["errors"] = 1;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    std::vector<const pd::ResolvedJob*> matched;
    for (const auto& j : p.jobs) {
        if (j.display_id == asset_id || j.id == asset_id) matched.push_back(&j);
    }
    if (matched.empty()) {
        pd::add_diag(diagnostics, "error", "project.asset.unknown",
                     "asset '" + asset_id + "' was not found in the manifest", "", asset_id);
        out["success"] = false;
        out["errors"] = 1;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    // Locate the manifest entry and last build entry.
    const pd::ResolvedJob* first = matched.front();
    nlohmann::json manifest_entry = p.manifest["assets"][first->asset_index];
    nlohmann::json last_build = nullptr;
    std::error_code ec;
    const fs::path report_path = p.out_dir / "assets.json";
    if (fs::exists(report_path, ec)) {
        nlohmann::json report;
        std::string err;
        if (pd::read_json_file(report_path, report, err) && report.is_object() &&
            report.contains("assets") && report["assets"].is_array()) {
            for (const auto& entry : report["assets"]) {
                if (!entry.is_object()) continue;
                const std::string sid = entry.value("id", "");
                const std::string svar = entry.value("variant", "");
                const bool same_variant = svar == first->variant_id;
                if (sid == asset_id || (sid == first->id && same_variant)) {
                    last_build = entry;
                    break;
                }
            }
        }
    }
    nlohmann::json variants = nlohmann::json::array();
    for (const auto* j : matched) {
        nlohmann::json vj = nlohmann::json::object();
        vj["id"] = j->display_id;
        if (!j->variant_id.empty()) vj["variant"] = j->variant_id;
        vj["family"] = j->family;
        if (!j->template_name.empty()) vj["template"] = j->template_name;
        else vj["source"] = j->source_rel;
        vj["style"] = j->style_name;
        vj["styleOverrides"] = j->style_overrides;
        vj["seed"] = j->seed;
        if (j->has_size) vj["size"] = nlohmann::json::array({j->width, j->height});
        vj["pivot"] = nlohmann::json::array({j->pivot_x, j->pivot_y});
        vj["params"] = j->params;
        variants.push_back(std::move(vj));
    }
    out["success"] = true;
    out["assetId"] = asset_id;
    out["asset"] = manifest_entry;
    out["variants"] = variants;
    out["lastBuild"] = last_build;
    out["diagnostics"] = diagnostics_json(diagnostics);
    return true;
}

bool project_init(const std::string& dir_arg, const std::string& style,
                  const std::string& families, nlohmann::json& out,
                  std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    out = nlohmann::json::object();
    out["schema"] = "pml.init/1";
    out["success"] = false;
    std::error_code ec;
    fs::path dir = dir_arg.empty() ? fs::current_path(ec) : fs::path(dir_arg);
    if (dir.is_relative()) dir = fs::current_path(ec) / dir;
    dir = dir.lexically_normal();

    const fs::path manifest_path = dir / "pml.project.json";
    if (fs::exists(manifest_path, ec)) {
        pd::add_diag(diagnostics, "error", "project.io.exists",
                     "pml.project.json already exists in " + dir.string() + "; refusing to overwrite",
                     "Choose a new directory or remove the existing manifest");
        out["errors"] = 1;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }

    std::string base = pd::trim_ascii(style);
    std::string pack_name = "project-style";
    std::string extends = "cel";
    if (!base.empty()) {
        if (base == "cel" || base == "pixel" || base == "flat") {
            extends = base;
        } else if (pd::is_valid_pack_name(base)) {
            pack_name = base;
            extends = "cel";
        } else {
            pd::add_diag(diagnostics, "error", "project.schema.invalid",
                         "invalid style name '" + base + "'", "Use a lowercase pack name or a built-in base");
            out["errors"] = 1;
            out["diagnostics"] = diagnostics_json(diagnostics);
            return false;
        }
    }

    // Style pack with roles/ramps used by built-in templates.
    nlohmann::json palette_roles = {
        {"primary", "#4f9d69"}, {"secondary", "#8a6a4a"}, {"danger", "#b4453f"},
        {"accent", "#d8a848"}, {"neutral", "#d8d2c4"}, {"water", "#3a6f86"},
        {"shadow", "#1a2230"}, {"highlight", "#ffffff"}};
    nlohmann::json palette_ramps = {
        {"fire", {"#4d1a1a", "#93302c", "#d2673c", "#f0b25a"}},
        {"ice", {"#16324a", "#2b6b8c", "#58c7d8", "#d8f3fa"}},
        {"nature", {"#182a20", "#2e5138", "#4f9d69", "#84b574"}},
        {"leaf", {"#1c3a26", "#2e6a3f", "#4f9d69", "#a3d977"}},
        {"wood", {"#2b1d12", "#4a3324", "#755438", "#a37a52"}},
        {"stone", {"#1a1c24", "#343a46", "#596173", "#8a94a6"}},
        {"dirt", {"#241a14", "#4a3324", "#755438", "#a37a52"}},
        {"moss", {"#182a20", "#2e5138", "#4d7f56", "#84b574"}},
        {"panel", {"#d7dfec", "#eef2f8", "#ffffff"}},
        {"primary", {"#1f4fa8", "#3d7eff", "#8fb4ff"}},
        {"neutral", {"#8c98aa", "#c3cbd8", "#eef2f8"}}};
    nlohmann::json style_json = nlohmann::json::object();
    style_json["schema"] = "pml.style/1";
    style_json["name"] = pack_name;
    style_json["description"] = "Starter style pack generated by pml project init";
    style_json["version"] = "0.1.0";
    style_json["extends"] = extends;
    style_json["palette"] = {{"outline", "#1a2230"}, {"roles", palette_roles}, {"ramps", palette_ramps}};
    style_json["ui"] = {{"panelFill", "#eef2f8"}, {"panelStroke", "#24324a"},
                        {"text", "#142033"}, {"fontScale", 1.0}, {"cornerRadius", 4}};
    style_json["constraints"] = {{"paletteOnly", true}, {"margin", 4}, {"minContrast", 3.0},
                                 {"maxColors", 24}, {"lock", {"palette"}}};

    std::string family_list = pd::trim_ascii(families);
    if (family_list.empty()) family_list = "icon,tile";
    std::vector<std::string> fams;
    std::stringstream fss(family_list);
    std::string item;
    while (std::getline(fss, item, ',')) {
        item = pd::trim_ascii(item);
        if (!item.empty()) fams.push_back(item);
    }

    nlohmann::json assets = nlohmann::json::array();
    for (const auto& fam : fams) {
        if (fam == "icon") {
            assets.push_back({{"id", "icons/sample"}, {"template", "icon.item"},
                              {"params", {{"kind", "potion"}, {"palette", "nature"}}},
                              {"size", {64, 64}}, {"seed", 1}});
        } else if (fam == "tile") {
            assets.push_back({{"id", "tiles/sample-grass"}, {"template", "tile.terrain"},
                              {"params", {{"kind", "grass"}, {"seamless", true}, {"density", "lush"}}},
                              {"size", {64, 64}}, {"seed", 1}});
        } else if (fam == "character") {
            assets.push_back({{"id", "characters/sample"}, {"template", "character.hero"},
                              {"params", {{"directions", {"front", "back"}},
                                          {"idleFrames", 2}, {"walkFrames", 2}, {"fps", 8}}},
                              {"size", {64, 96}}, {"pivot", {0.5, 0.9}}, {"seed", 1}});
        } else {
            pd::add_diag(diagnostics, "warning", "project.init.unknown-family",
                         "unknown scaffold family '" + fam + "' (expected icon/tile/character)",
                         "", "", "");
        }
    }
    if (assets.empty()) {
        assets.push_back({{"id", "icons/sample"}, {"template", "icon.item"},
                          {"params", {{"kind", "potion"}, {"palette", "nature"}}},
                          {"size", {64, 64}}, {"seed", 1}});
    }

    std::string proj_name = dir.filename().string();
    if (proj_name.empty() || !pd::is_valid_project_name(proj_name)) proj_name = "pml-project";
    nlohmann::json manifest = nlohmann::json::object();
    manifest["schema"] = "pml.project/1";
    manifest["name"] = proj_name;
    manifest["description"] = "PML asset project";
    manifest["version"] = "0.1.0";
    manifest["style"] = nlohmann::json::array({"styles/" + pack_name + ".style.json"});
    manifest["out"] = "dist/assets";
    manifest["exports"] = nlohmann::json::array({"png", "atlas", "contact-sheet"});
    manifest["assets"] = assets;

    const fs::path style_path = dir / "styles" / (pack_name + ".style.json");
    fs::create_directories(dir / "styles", ec);
    if (!pd::write_text_file(style_path, style_json.dump(2) + "\n")) {
        pd::add_diag(diagnostics, "error", "project.io.write",
                     "failed to write " + style_path.string());
        out["errors"] = 1;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    if (!pd::write_text_file(manifest_path, manifest.dump(2) + "\n")) {
        pd::add_diag(diagnostics, "error", "project.io.write",
                     "failed to write " + manifest_path.string());
        out["errors"] = 1;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    out["success"] = true;
    out["dir"] = dir.string();
    out["manifest"] = manifest_path.string();
    out["style"] = pack_name;
    out["files"] = nlohmann::json::array({"pml.project.json", "styles/" + pack_name + ".style.json"});
    out["assets"] = assets.size();
    out["diagnostics"] = diagnostics_json(diagnostics);
    return true;
}

// ==========================================================================================================================================================================================================================================═
// Catalogs — styles and templates (M5 agent-facing tools)
// ==========================================================================================================================================================================================================================================═

namespace {

void flatten_token_paths(const nlohmann::json& j, const std::string& prefix, nlohmann::json& out) {
    if (!j.is_object()) return;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string path = prefix.empty() ? it.key() : prefix + "." + it.key();
        if (it.value().is_object()) flatten_token_paths(it.value(), path, out);
        else out.push_back(path);
    }
}

/// Load every style pack of a project into a scratch context and return the
/// resolved packs that load cleanly.
std::vector<StylePack> load_project_style_packs(pd::LoadedProject& p,
                                                std::vector<ProjectDiagnostic>& diagnostics) {
    std::vector<StylePack> packs;
    PMLContext scratch;
    scratch.reset();
    PMLContextScope scope(scratch);
    for (const auto& abs : p.style_abs_paths) {
        auto loaded = scratch.styles->load_style_pack_file(abs);
        if (!loaded) {
            pd::add_diag(diagnostics, "error",
                         pd::normalize_code(loaded.error().message, "style.schema.invalid"),
                         loaded.error().message, loaded.error().repair_hint.value_or(""), "", abs);
            continue;
        }
        auto resolved = scratch.styles->resolve_style_pack(*loaded);
        if (!resolved) {
            pd::add_diag(diagnostics, "error",
                         pd::normalize_code(resolved.error().message, "style.schema.invalid"),
                         resolved.error().message, resolved.error().repair_hint.value_or(""), "", abs);
            continue;
        }
        packs.push_back(*resolved);
    }
    return packs;
}

} // namespace

bool project_list_styles(const std::string& manifest, nlohmann::json& out,
                         std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    const auto packs = load_project_style_packs(p, diagnostics);
    nlohmann::json styles = nlohmann::json::array();
    for (const auto& pack : packs) {
        nlohmann::json groups = nlohmann::json::array();
        for (auto it = pack.tokens.begin(); it != pack.tokens.end(); ++it) groups.push_back(it.key());
        nlohmann::json entry = nlohmann::json::object();
        entry["name"] = pack.name;
        entry["description"] = pack.description;
        entry["version"] = pack.version;
        entry["base"] = pack.base;
        entry["extends"] = pack.extends;
        entry["lockedGroups"] = pack.constraints.lock;
        entry["tokenGroups"] = groups;
        entry["paletteColors"] = pack.palette_colors().size();
        entry["antiAlias"] = pack.anti_aliased();
        nlohmann::json constraints = nlohmann::json::object();
        constraints["paletteOnly"] = pack.constraints.palette_only;
        if (pack.constraints.margin) constraints["margin"] = *pack.constraints.margin;
        if (pack.constraints.max_colors) constraints["maxColors"] = *pack.constraints.max_colors;
        if (pack.constraints.min_contrast) {
            constraints["minContrast"] = *pack.constraints.min_contrast;
        }
        entry["constraints"] = std::move(constraints);
        entry["default"] = (pack.name == p.default_style);
        styles.push_back(std::move(entry));
    }
    int errors = 0, warnings = 0;
    count_diags(diagnostics, errors, warnings);
    out = nlohmann::json::object();
    out["schema"] = "pml.styles/1";
    out["success"] = loaded && errors == 0;
    out["project"] = p.name;
    out["manifest"] = p.manifest_path.string();
    out["defaultStyle"] = p.default_style;
    out["styles"] = std::move(styles);
    out["errors"] = errors;
    out["warnings"] = warnings;
    out["diagnostics"] = diagnostics_json(diagnostics);
    return out["success"].get<bool>();
}

bool project_describe_style(const std::string& manifest, const std::string& name,
                            nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    const auto packs = load_project_style_packs(p, diagnostics);
    const StylePack* found = nullptr;
    for (const auto& pack : packs) {
        if (pack.name == name) {
            found = &pack;
            break;
        }
    }
    out = nlohmann::json::object();
    out["schema"] = "pml.style.describe/1";
    out["project"] = p.name;
    if (!found) {
        pd::add_diag(diagnostics, "error", "project.style.unknown",
                     "style pack '" + name + "' is not defined by the project",
                     "Call list_styles to see the available pack names", "", p.manifest_path.string());
        out["success"] = false;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    nlohmann::json roles = nlohmann::json::array();
    if (const auto* r = found->find_token("palette.roles"); r && r->is_object()) {
        for (auto it = r->begin(); it != r->end(); ++it) roles.push_back(it.key());
    }
    nlohmann::json ramps = nlohmann::json::array();
    if (const auto* r = found->find_token("palette.ramps"); r && r->is_object()) {
        for (auto it = r->begin(); it != r->end(); ++it) ramps.push_back(it.key());
    }
    nlohmann::json token_paths = nlohmann::json::array();
    flatten_token_paths(found->tokens, "", token_paths);
    nlohmann::json constraints = nlohmann::json::object();
    constraints["paletteOnly"] = found->constraints.palette_only;
    if (found->constraints.margin) constraints["margin"] = *found->constraints.margin;
    if (found->constraints.max_colors) constraints["maxColors"] = *found->constraints.max_colors;
    if (found->constraints.min_contrast) constraints["minContrast"] = *found->constraints.min_contrast;
    constraints["lock"] = found->constraints.lock;

    out["success"] = loaded;
    out["name"] = found->name;
    out["description"] = found->description;
    out["version"] = found->version;
    out["base"] = found->base;
    out["extends"] = found->extends;
    out["antiAlias"] = found->anti_aliased();
    out["constraints"] = std::move(constraints);
    out["palette"] = nlohmann::json{{"roles", roles}, {"ramps", ramps},
                                    {"colors", found->palette_colors()}};
    out["tokens"] = found->tokens;
    out["tokenPaths"] = std::move(token_paths);
    out["diagnostics"] = diagnostics_json(diagnostics);
    return out["success"].get<bool>();
}

bool project_list_templates(const std::string& manifest, const std::string& category,
                            nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    nlohmann::json templates = nlohmann::json::array();
    for (const auto& [name, tmpl] : p.templates) {
        if (!tmpl) continue;
        if (!category.empty() && tmpl->category != category) continue;
        nlohmann::json entry = nlohmann::json::object();
        entry["name"] = tmpl->name;
        entry["category"] = tmpl->category;
        entry["title"] = tmpl->title;
        entry["version"] = tmpl->version;
        entry["summary"] = tmpl->description;
        entry["outputs"] = tmpl->outputs.value("kind", std::string("single"));
        entry["params"] = tmpl->properties.is_object() ? tmpl->properties.size() : 0;
        entry["requiredParams"] = tmpl->required_params;
        entry["tags"] = tmpl->tags;
        templates.push_back(std::move(entry));
    }
    int errors = 0, warnings = 0;
    count_diags(diagnostics, errors, warnings);
    out = nlohmann::json::object();
    out["schema"] = "pml.templates/1";
    out["success"] = loaded && errors == 0;
    out["project"] = p.name;
    out["manifest"] = p.manifest_path.string();
    out["category"] = category;
    out["templates"] = std::move(templates);
    out["errors"] = errors;
    out["warnings"] = warnings;
    out["diagnostics"] = diagnostics_json(diagnostics);
    return out["success"].get<bool>();
}

bool project_describe_template(const std::string& manifest, const std::string& name,
                               nlohmann::json& out, std::vector<ProjectDiagnostic>& diagnostics) {
    diagnostics.clear();
    pd::LoadedProject p;
    const bool loaded = pd::load_project(manifest, diagnostics, p);
    out = nlohmann::json::object();
    out["schema"] = "pml.template.describe/1";
    out["project"] = p.name;
    auto it = p.templates.find(name);
    if (it == p.templates.end() || !it->second) {
        pd::add_diag(diagnostics, "error", "project.template.unknown",
                     "template '" + name + "' is not available to the project",
                     "Call list_templates to see built-ins and manifest overrides", "",
                     p.manifest_path.string());
        out["success"] = false;
        out["diagnostics"] = diagnostics_json(diagnostics);
        return false;
    }
    const auto& t = *it->second;
    out["success"] = loaded;
    out["name"] = t.name;
    out["category"] = t.category;
    out["title"] = t.title;
    out["version"] = t.version;
    out["description"] = t.description;
    out["entry"] = t.entry;
    out["implementation"] = t.implementation_rel;
    out["metadataPath"] = t.metadata_path;
    out["defaults"] = t.defaults;
    out["params"] = t.properties;
    out["requiredParams"] = t.required_params;
    out["additionalProperties"] = t.additional_properties;
    out["outputs"] = t.outputs;
    out["tags"] = t.tags;
    out["metadata"] = t.metadata;
    out["diagnostics"] = diagnostics_json(diagnostics);
    return out["success"].get<bool>();
}

} // namespace pml

// ==========================================================================================================================================================================================================================================═
// Convenience wrapper implemented in builder.cpp
// ==========================================================================================================================================================================================================================================═

namespace pml {
ProjectBuildResult project_build(const ProjectBuildOptions& options) {
    return project_detail::build_project_impl(options);
}
} // namespace pml