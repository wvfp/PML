// ==========================================================================================================================================================================================================================================═
// Output path resolution tests — shared policy for render builtins and CLI -o
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/api/api.h"
#include "pml/api/context.h"
#include "pml/graphics/output_path.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

class TempDir {
public:
    TempDir()
        : root_(fs::temp_directory_path() /
                ("pml_path_test_" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(root_);
    }

    ~TempDir() {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    const fs::path& root() const { return root_; }

    fs::path write(const fs::path& rel, const std::string& content) const {
        const fs::path path = root_ / rel;
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
        return path;
    }

private:
    fs::path root_;
};

class CwdGuard {
public:
    explicit CwdGuard(const fs::path& dir) : old_(fs::current_path()) {
        fs::current_path(dir);
    }
    ~CwdGuard() {
        std::error_code ec;
        fs::current_path(old_, ec);
    }

private:
    fs::path old_;
};

fs::path normalized(const fs::path& p) {
    return p.lexically_normal();
}

}  // namespace

TEST(OutputPathPolicy, RelativeFilenameUsesSourceDirWithoutOutputDir) {
    TempDir tmp;
    pml::PMLContext ctx;
    pml::PMLContextScope scope(ctx);
    ctx.source_dir = (tmp.root() / "scripts").string();
    ctx.output_dir.clear();

    auto resolved = pml::resolve_output_path("simple.png");
    ASSERT_TRUE(resolved.has_value()) << resolved.error().message;
    EXPECT_EQ(fs::path(*resolved), normalized(tmp.root() / "scripts" / "simple.png"));
}

TEST(OutputPathPolicy, OutputDirPreservesSubdirectoriesAndNormalises) {
    TempDir tmp;
    pml::PMLContext ctx;
    pml::PMLContextScope scope(ctx);
    ctx.source_dir = (tmp.root() / "scripts").string();
    ctx.output_dir = (tmp.root() / "out").string();

    auto nested = pml::resolve_output_path("sub/dir/icon.png");
    ASSERT_TRUE(nested.has_value()) << nested.error().message;
    EXPECT_EQ(fs::path(*nested), normalized(tmp.root() / "out" / "sub" / "dir" / "icon.png"));

    auto collapsed = pml::resolve_output_path("sub/../icon.png");
    ASSERT_TRUE(collapsed.has_value()) << collapsed.error().message;
    EXPECT_EQ(fs::path(*collapsed), normalized(tmp.root() / "out" / "icon.png"));
}

TEST(OutputPathPolicy, OutputDirRejectsParentTraversal) {
    TempDir tmp;
    pml::PMLContext ctx;
    pml::PMLContextScope scope(ctx);
    ctx.output_dir = (tmp.root() / "out").string();

    auto escaped = pml::resolve_output_path("../escape.png");
    ASSERT_FALSE(escaped.has_value());
    EXPECT_NE(escaped.error().message.find("escapes output directory"), std::string::npos);

    auto nested_escape = pml::resolve_output_path("sub/../../escape.png");
    EXPECT_FALSE(nested_escape.has_value());
}

TEST(OutputPathPolicy, AbsoluteFilenameIsHonouredWithOutputDir) {
    TempDir tmp;
    pml::PMLContext ctx;
    pml::PMLContextScope scope(ctx);
    ctx.output_dir = (tmp.root() / "out").string();

    const fs::path absolute = tmp.root() / "abs" / "icon.png";
    auto resolved = pml::resolve_output_path(absolute.string());
    ASSERT_TRUE(resolved.has_value()) << resolved.error().message;
    EXPECT_EQ(fs::path(*resolved), normalized(absolute));
}

TEST(OutputPathPolicy, PrepareOutputPathCreatesParentDirectories) {
    TempDir tmp;
    pml::PMLContext ctx;
    pml::PMLContextScope scope(ctx);
    ctx.output_dir = (tmp.root() / "out").string();

    auto prepared = pml::prepare_output_path("deep/nested/icon.png");
    ASSERT_TRUE(prepared.has_value()) << prepared.error().message;
    EXPECT_TRUE(fs::is_directory(tmp.root() / "out" / "deep" / "nested"));
    EXPECT_EQ(fs::path(*prepared),
              normalized(tmp.root() / "out" / "deep" / "nested" / "icon.png"));
}

TEST(OutputPathPolicy, ExecuteFileWithRelativePathSetsAbsoluteSourceDir) {
    TempDir tmp;
    tmp.write("scripts/hello.pml", "(define x 1)\n");
    CwdGuard cwd(tmp.root());

    pml::PMLRuntime rt;
    auto result = rt.execute_file("scripts/hello.pml");
    ASSERT_TRUE(result.success) << (result.error ? result.error->dump() : "no error");
    EXPECT_TRUE(fs::path(rt.context().source_dir).is_absolute());
    EXPECT_EQ(fs::path(rt.context().source_dir), normalized(tmp.root() / "scripts"));
}

#ifdef PML_USE_SKIA

TEST(OutputPathIntegration, RenderSetAndSpritesheetCreateFreshOutputDirs) {
    TempDir tmp;
    pml::PMLRuntime rt;
    {
        pml::PMLContextScope scope(rt.context());
        rt.context().output_dir = (tmp.root() / "fresh" / "out").string();

        auto rs = rt.execute(
            "(render-set \"icons/sub/icon\" :content (circle 16 16 8 :fill \"#f00\") "
            ":scales (list 1 2) :base-size (list 16 16))");
        ASSERT_TRUE(rs.success) << (rs.error ? rs.error->dump() : "no error");
        EXPECT_TRUE(fs::exists(tmp.root() / "fresh" / "out" / "icons" / "sub" / "icon@1x.png"));
        EXPECT_TRUE(fs::exists(tmp.root() / "fresh" / "out" / "icons" / "sub" / "icon@2x.png"));

        auto ss = rt.execute(
            "(render-spritesheet \"sheets/sub/sheet.png\" "
            "(circle 8 8 4 :fill \"#0f0\") :cols 1 :cell-width 16 :cell-height 16)");
        ASSERT_TRUE(ss.success) << (ss.error ? ss.error->dump() : "no error");
        EXPECT_TRUE(fs::exists(tmp.root() / "fresh" / "out" / "sheets" / "sub" / "sheet.png"));
    }
}

TEST(OutputPathIntegration, CompositionRenderHonoursOutputDir) {
    TempDir tmp;
    const auto script = tmp.write("scripts/comp.pml",
        "(set-backend! \"skia\")\n"
        "(define comp (make-composition \"cprobe\" 16 16 :bg \"#000000\"))\n"
        "(define bg (make-layer \"bg\" (rect 0 0 16 16 :fill \"#ff0000\")))\n"
        "(set! comp (composition-add comp bg))\n"
        "(composition-render comp \"custom.png\")\n");

    pml::PMLRuntime rt;
    {
        pml::PMLContextScope scope(rt.context());
        rt.context().output_dir = (tmp.root() / "out").string();
        auto result = rt.execute_file(script.string());
        ASSERT_TRUE(result.success) << (result.error ? result.error->dump() : "no error");
        EXPECT_TRUE(fs::exists(tmp.root() / "out" / "custom.png"));
        EXPECT_FALSE(fs::exists(tmp.root() / "scripts" / "custom.png"));
        ASSERT_EQ(rt.context().rendered_compositions.size(), 1u);
        EXPECT_EQ(rt.context().rendered_compositions[0], "cprobe");
        ASSERT_EQ(result.files.size(), 1u);
        EXPECT_EQ(fs::path(result.files[0]), normalized(tmp.root() / "out" / "custom.png"));
    }
}

#endif  // PML_USE_SKIA
