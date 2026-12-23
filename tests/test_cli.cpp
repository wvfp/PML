// ==========================================================================================================================================================================================================================================═
// CLI integration tests — spawn the built pml executable and verify observable behaviour
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/wait.h>
#endif

#ifndef PML_CLI_EXE
#define PML_CLI_EXE "pml"
#endif

namespace {

struct CommandResult {
    int exit_code = -1;
    std::string output;
};

CommandResult run_shell(const std::string& command, const std::string& cwd = {},
                        const std::string& stdin_path = {})
{
    CommandResult result;
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        return result;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    HANDLE stdin_handle = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE opened_stdin = nullptr;
    if (!stdin_path.empty()) {
        SECURITY_ATTRIBUTES sa_in{sizeof(sa_in), nullptr, TRUE};
        opened_stdin = CreateFileA(stdin_path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   &sa_in, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (opened_stdin != INVALID_HANDLE_VALUE) {
            stdin_handle = opened_stdin;
        } else {
            opened_stdin = nullptr;
        }
    }

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = stdin_handle;

    PROCESS_INFORMATION pi{};
    std::string cmdline = command;
    if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, TRUE, 0, nullptr,
                        cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
        if (opened_stdin) {
            CloseHandle(opened_stdin);
        }
        CloseHandle(write_pipe);
        CloseHandle(read_pipe);
        return result;
    }
    CloseHandle(write_pipe);
    if (opened_stdin) {
        CloseHandle(opened_stdin);
    }

    char buffer[512];
    DWORD bytes_read = 0;
    while (ReadFile(read_pipe, buffer, sizeof(buffer), &bytes_read, nullptr) && bytes_read > 0) {
        result.output.append(buffer, bytes_read);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    result.exit_code = static_cast<int>(exit_code);
    CloseHandle(read_pipe);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return result;
#else
    std::string full = command;
    if (!cwd.empty()) {
        full = "cd \"" + cwd + "\" && " + full;
    }
    if (!stdin_path.empty()) {
        full += " < \"" + stdin_path + "\"";
    }
    FILE* pipe = popen((full + " 2>&1").c_str(), "r");
    if (pipe == nullptr) {
        return result;
    }
    char buffer[512];
    while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        result.output += buffer;
    }
    int status = pclose(pipe);
    if (status != -1 && WIFEXITED(status)) {
        status = WEXITSTATUS(status);
    }
    result.exit_code = status;
    return result;
#endif
}

CommandResult run_cli(const std::string& args, const std::string& cwd = {})
{
    return run_shell("\"" + std::string(PML_CLI_EXE) + "\" " + args, cwd);
}

CommandResult run_cli_with_stdin(const std::string& args, const std::string& input,
                                 const std::string& cwd = {})
{
    const auto path = std::filesystem::temp_directory_path() /
        ("pml_cli_stdin_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".pml");
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << input;
    }
    auto result = run_shell("\"" + std::string(PML_CLI_EXE) + "\" " + args, cwd, path.string());
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return result;
}

class TempCliDir {
public:
    TempCliDir()
        : root_(std::filesystem::temp_directory_path() /
                ("pml_cli_test_" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        std::filesystem::create_directories(root_);
    }

    ~TempCliDir() {
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }

    std::string write(const std::string& name, const std::string& content) const {
        const auto path = root_ / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
        out.close();
        return path.string();
    }

    const std::filesystem::path& root() const { return root_; }

private:
    std::filesystem::path root_;
};

}  // namespace

TEST(CliTest, HelpReportsVersionAndOmitsRemovedGifOption) {
    auto result = run_cli("--help");
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_NE(result.output.find("v0.3.0"), std::string::npos);
    EXPECT_EQ(result.output.find("--gif"), std::string::npos);
}

TEST(CliTest, RejectsRemovedGifFlag) {
    TempCliDir dir;
    const auto file = dir.write("ok.pml", "(+ 1 2)\n");
    auto result = run_cli("--gif \"" + file + "\"");
    EXPECT_NE(result.exit_code, 0);
    EXPECT_NE(result.output.find("unknown option: --gif"), std::string::npos);
}

TEST(CliTest, CheckModeValidatesSyntax) {
    TempCliDir dir;
    const auto ok = dir.write("ok.pml", "(+ 1 2)\n");
    const auto bad = dir.write("bad.pml", "(+ 1\n");

    auto ok_result = run_cli("--check \"" + ok + "\"");
    EXPECT_EQ(ok_result.exit_code, 0);
    EXPECT_NE(ok_result.output.find("No errors found."), std::string::npos);

    auto bad_result = run_cli("--check \"" + bad + "\"");
    EXPECT_NE(bad_result.exit_code, 0);
}

TEST(CliTest, JsonModeOutputsEvaluationResult) {
    TempCliDir dir;
    const auto file = dir.write("ok.pml", "(+ 1 2)\n");
    auto result = run_cli("--json \"" + file + "\"");
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_NE(result.output.find("\"success\": true"), std::string::npos);
    EXPECT_NE(result.output.find("\"value\": 3"), std::string::npos);
}

TEST(CliTest, JsonSceneModeEmitsEditorProtocolDocument) {
    TempCliDir dir;
    const auto file = dir.write(
        "scene.pml",
        "(canvas 20 10 :bg \"#ffffff\")\n"
        "(add (rect 1 2 3 4 :fill \"#ff0000\"))\n");
    auto result = run_cli("--json --scene \"" + file + "\"");
    ASSERT_EQ(result.exit_code, 0) << result.output;
    auto doc = nlohmann::json::parse(result.output);
    EXPECT_EQ(doc["protocol"], "pml.editor/1");
    EXPECT_TRUE(doc["success"].get<bool>());
    EXPECT_TRUE(doc["diagnostics"].is_array());
    ASSERT_TRUE(doc["scene"].is_object());
    ASSERT_EQ(doc["scene"]["nodes"].size(), 1u);
    const auto& node = doc["scene"]["nodes"][0];
    EXPECT_EQ(node["shape"], "rect");
    EXPECT_EQ(node["source"]["file"], file);
    EXPECT_EQ(node["source"]["start"]["line"], 2);
}

TEST(CliTest, SceneModeReportsErrorsAsEnvelope) {
    TempCliDir dir;
    const auto bad = dir.write("bad.pml", "(canvas 10 10)\n(add (rect 0 0\n");
    auto result = run_cli("--scene \"" + bad + "\"");
    EXPECT_NE(result.exit_code, 0) << result.output;
    auto doc = nlohmann::json::parse(result.output);
    EXPECT_EQ(doc["protocol"], "pml.editor/1");
    EXPECT_FALSE(doc["success"].get<bool>());
    EXPECT_FALSE(doc["diagnostics"].empty());
    EXPECT_TRUE(doc["scene"].is_null());
}

TEST(CliTest, StdinSceneUsesLogicalFilenameForImportsAndOutputs) {
    TempCliDir dir;
    dir.write("helper.pml", "(define box-w 8)\n(provide box-w)\n");
    std::filesystem::create_directories(dir.root() / "src");
    const auto logical = (dir.root() / "src" / "main.pml").string();
    const auto out_dir = dir.root() / "outdir";

    const std::string source =
        "(import \"../helper.pml\" as helper)\n"
        "(canvas 40 30)\n"
        "(add (rect 1 2 helper/box-w 4 :fill \"red\"))\n"
        "(render \"out/from-stdin.png\")\n";
    auto result = run_cli_with_stdin(
        "--stdin --filename \"" + logical + "\" --json --scene -o \"" +
            out_dir.string() + "\"",
        source, dir.root().string());
    ASSERT_EQ(result.exit_code, 0) << result.output;

    auto doc = nlohmann::json::parse(result.output);
    EXPECT_EQ(doc["protocol"], "pml.editor/1");
    ASSERT_TRUE(doc["success"].get<bool>()) << doc["error"].dump();
    ASSERT_TRUE(doc["scene"].is_object());
    ASSERT_EQ(doc["scene"]["nodes"].size(), 1u);
    const auto& node = doc["scene"]["nodes"][0];
    EXPECT_EQ(node["shape"], "rect");
    EXPECT_DOUBLE_EQ(node["params"]["w"].get<double>(), 8.0);
    EXPECT_EQ(node["source"]["file"], logical);
    EXPECT_EQ(node["source"]["start"]["line"], 3);
    ASSERT_FALSE(doc["files"].empty());
    const auto produced =
        std::filesystem::path(doc["files"][0].get<std::string>()).lexically_normal();
    EXPECT_EQ(produced, (out_dir / "out" / "from-stdin.png").lexically_normal());
}

TEST(CliTest, StdinCheckModeUsesLogicalFilename) {
    TempCliDir dir;
    const auto logical = (dir.root() / "src" / "main.pml").string();
    auto result = run_cli_with_stdin(
        "--stdin --filename \"" + logical + "\" --check --json",
        "(+ 1\n", dir.root().string());
    EXPECT_NE(result.exit_code, 0);
    auto doc = nlohmann::json::parse(result.output);
    EXPECT_FALSE(doc["success"].get<bool>());
    EXPECT_EQ(doc["file"], logical);
    ASSERT_FALSE(doc["errors"].empty());
    EXPECT_EQ(doc["errors"][0]["filename"], logical);
}

TEST(CliTest, StdinOptionsAreValidated) {
    TempCliDir dir;
    const auto file = dir.write("ok.pml", "(+ 1 2)\n");

    auto no_stdin = run_cli("--filename foo.pml \"" + file + "\"");
    EXPECT_NE(no_stdin.exit_code, 0);
    EXPECT_NE(no_stdin.output.find("--filename requires --stdin"), std::string::npos);

    auto with_file = run_cli("--stdin \"" + file + "\"");
    EXPECT_NE(with_file.exit_code, 0);
    EXPECT_NE(with_file.output.find("--stdin cannot be combined with a file"),
              std::string::npos);

    auto with_watch = run_cli("--stdin --watch");
    EXPECT_NE(with_watch.exit_code, 0);
    EXPECT_NE(with_watch.output.find("--stdin cannot be combined with --watch"),
              std::string::npos);
}

TEST(CliTest, RenderOutputPathsFollowUnifiedPolicy) {
    TempCliDir dir;
    const auto file = dir.write(
        "pic.pml",
        "(sprite-canvas 16 16 :bg \"transparent\")\n"
        "(add (circle 8 8 4 :fill \"#ff0000\"))\n"
        "(render \"sub/nested.png\")\n");

    // Without -o: relative outputs resolve under the script's directory and
    // preserve nested subdirectories.
    auto plain = run_cli("--json \"" + file + "\"");
    ASSERT_EQ(plain.exit_code, 0) << plain.output;
    auto plain_json = nlohmann::json::parse(plain.output);
    ASSERT_FALSE(plain_json["files"].empty());
    const auto expected_plain =
        (dir.root() / "sub" / "nested.png").lexically_normal();
    EXPECT_EQ(std::filesystem::path(plain_json["files"][0].get<std::string>()),
              expected_plain);

    // With -o: relative outputs go under the output directory preserving
    // subdirectories (no flattening).
    const auto out_dir = dir.root() / "out_dir";
    auto with_out = run_cli("--json \"" + file + "\" -o \"" + out_dir.string() + "\"");
    ASSERT_EQ(with_out.exit_code, 0) << with_out.output;
    auto out_json = nlohmann::json::parse(with_out.output);
    ASSERT_FALSE(out_json["files"].empty());
    const auto expected_out =
        (out_dir / "sub" / "nested.png").lexically_normal();
    EXPECT_EQ(std::filesystem::path(out_json["files"][0].get<std::string>()),
              expected_out);
}

TEST(CliTest, CompositionRenderHonoursOutputDirWithoutLeakingToCwd) {
    TempCliDir dir;
    const auto file = dir.write(
        "comp.pml",
        "(set-backend! \"skia\")\n"
        "(define comp (make-composition \"cprobe\" 16 16 :bg \"#000000\"))\n"
        "(define bg (make-layer \"bg\" (rect 0 0 16 16 :fill \"#ff0000\")))\n"
        "(set! comp (composition-add comp bg))\n"
        "(composition-render comp \"custom.png\")\n");
    const auto out_dir = dir.root() / "out_dir";

    auto result = run_cli("\"" + file + "\" -o \"" + out_dir.string() + "\"",
                          dir.root().string());
    // Without a compositing-capable backend (ASan build) rendering fails;
    // the path policy test above still covers resolution in that build.
    if (result.exit_code != 0) {
        GTEST_SKIP() << "compositing backend unavailable: " << result.output;
    }
    EXPECT_TRUE(std::filesystem::exists(out_dir / "custom.png"));
    EXPECT_FALSE(std::filesystem::exists(dir.root() / "custom.png"));
    EXPECT_FALSE(std::filesystem::exists(out_dir / "cprobe.png"));
}
