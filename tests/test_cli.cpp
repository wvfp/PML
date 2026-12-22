// ==========================================================================================================================================================================================================================================═
// CLI integration tests — spawn the built pml executable and verify observable behaviour
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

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

CommandResult run_shell(const std::string& command)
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

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::string cmdline = command;
    if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                        &si, &pi)) {
        CloseHandle(write_pipe);
        CloseHandle(read_pipe);
        return result;
    }
    CloseHandle(write_pipe);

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
    FILE* pipe = popen((command + " 2>&1").c_str(), "r");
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

CommandResult run_cli(const std::string& args)
{
    return run_shell("\"" + std::string(PML_CLI_EXE) + "\" " + args);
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
