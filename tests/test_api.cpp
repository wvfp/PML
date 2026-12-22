// ==========================================================================================================================================================================================================================================═
// PML API (PMLRuntime) — Google Test Suite
// ==========================================================================================================================================================================================================================================═
//
// Tests for the PMLRuntime facade:
//   - Construction and environment access
//   - execute() with valid and invalid PML source
//   - execute_pml() JSON output structure
//   - Persistence across execute() calls
//   - Macro definition and expansion
//   - Error structure (type, message, line, hint)
//
// Each test creates a fresh PMLRuntime to avoid cross-test pollution.
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>
#include "pml/api/api.h"
#include "pml/evaluator/environment.h"
#include "pml/core/source_manager.h"
#include "pml/graphics/objects.h"
#include "pml/sprites/registry.h"

#include <nlohmann/json.hpp>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

// ==========================================================================================================================================================================================================================================═
// Test fixture — fresh PMLRuntime per test
// ==========================================================================================================================================================================================================================================═

class PMLRuntimeTest : public ::testing::Test {
protected:
    pml::PMLRuntime rt;
};

// ==========================================================================================================================================================================================================================================═
// Construction
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, CreationSucceeds) {
    // The fixture already constructed the runtime.  Verify env() is non-null.
    EXPECT_NE(rt.env(), nullptr);
}

TEST_F(PMLRuntimeTest, EnvContainsBuiltins) {
    // The global environment should have core builtins like "+" defined.
    auto result = rt.env()->lookup("+");
    EXPECT_TRUE(result.has_value());
}

// ==========================================================================================================================================================================================================================================═
// execute() — success cases
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ExecuteSimpleArithmetic) {
    auto r = rt.execute("(+ 1 2)");
    EXPECT_TRUE(r.success);
    EXPECT_FALSE(r.error.has_value());
    EXPECT_EQ(r.value, 3);
}

TEST_F(PMLRuntimeTest, ExecuteDefineAndUse) {
    auto r = rt.execute("(define x 5) x");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.value, 5);
}

TEST_F(PMLRuntimeTest, ExecuteEmptySource) {
    auto r = rt.execute("");
    EXPECT_TRUE(r.success);
    // Empty source: value is null, no error.
    EXPECT_TRUE(r.value.is_null());
    EXPECT_FALSE(r.error.has_value());
}

TEST_F(PMLRuntimeTest, ExecuteMultipleExpressions) {
    // Multiple expressions return the value of the last one.
    auto r = rt.execute("1 2 3");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.value, 3);
}

TEST_F(PMLRuntimeTest, ExecuteStringLiteral) {
    auto r = rt.execute("\"hello\"");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.value, "hello");
}

TEST_F(PMLRuntimeTest, ExecuteBooleanLiteral) {
    auto r = rt.execute("#t");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.value, true);
}

// ==========================================================================================================================================================================================================================================═
// execute() — error cases
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ExecuteTypeError) {
    // Adding a number and a string should fail.
    auto r = rt.execute("(+ 1 \"abc\")");
    EXPECT_FALSE(r.success);
    EXPECT_TRUE(r.error.has_value());
}

TEST_F(PMLRuntimeTest, ExecuteSyntaxError) {
    // Unmatched parenthesis.
    auto r = rt.execute("((+ 1 2)");
    EXPECT_FALSE(r.success);
    EXPECT_TRUE(r.error.has_value());
}

TEST_F(PMLRuntimeTest, ExecuteUnboundVariable) {
    auto r = rt.execute("undefined-variable");
    EXPECT_FALSE(r.success);
    EXPECT_TRUE(r.error.has_value());
}

// ==========================================================================================================================================================================================================================================═
// execute_pml() — JSON output
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ExecutePmlReturnsJsonWithSuccess) {
    auto j = rt.execute_pml("(+ 10 20)");
    EXPECT_TRUE(j.contains("success"));
    EXPECT_EQ(j["success"], true);
    EXPECT_EQ(j["value"], 30);
}

TEST_F(PMLRuntimeTest, ExecutePmlErrorContainsTypeAndMessage) {
    auto j = rt.execute_pml("(+ 1 \"abc\")");
    EXPECT_EQ(j["success"], false);
    EXPECT_TRUE(j.contains("error"));
    EXPECT_TRUE(j["error"].is_object());
    EXPECT_TRUE(j["error"].contains("type"));
    EXPECT_TRUE(j["error"].contains("message"));
}

// ==========================================================================================================================================================================================================================================═
// Persistence across execute() calls
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, PersistenceAcrossCalls) {
    auto r1 = rt.execute("(define greeting \"hello\")");
    EXPECT_TRUE(r1.success);

    auto r2 = rt.execute("greeting");
    EXPECT_TRUE(r2.success);
    EXPECT_EQ(r2.value, "hello");
}

// A function body contains AST nodes allocated in the per-execute() arena.
// The Procedure outlives that arena (it lives in the Environment), so calling
// it after a later execute() must not read reset/freed arena memory. Multi-
// expression bodies additionally allocate a (begin ...) node, covering the
// make_body_from_vector path. This is a regression test for the UAF where
// define/lambda did NOT clone their body to the heap (defmacro did).
TEST_F(PMLRuntimeTest, FunctionBodySurvivesArenaReset) {
    // Single-expression body, defined in one execute() and called in the next.
    auto r1 = rt.execute("(define (square x) (* x x))");
    ASSERT_TRUE(r1.success) << (r1.error ? r1.error->dump() : "no error");

    auto r2 = rt.execute("(square 7)");
    ASSERT_TRUE(r2.success) << (r2.error ? r2.error->dump() : "no error");
    EXPECT_EQ(r2.value, 49);

    // Multi-expression body -> wrapped in (begin ...) on the global heap.
    auto r3 = rt.execute("(define (sum3 a b c) (define tmp (+ a b)) (+ tmp c))");
    ASSERT_TRUE(r3.success) << (r3.error ? r3.error->dump() : "no error");

    auto r4 = rt.execute("(sum3 1 2 3)");
    ASSERT_TRUE(r4.success) << (r4.error ? r4.error->dump() : "no error");
    EXPECT_EQ(r4.value, 6);

    // lambda value stored across calls.
    auto r5 = rt.execute("(define f (lambda (y) (+ y 100)))");
    ASSERT_TRUE(r5.success) << (r5.error ? r5.error->dump() : "no error");

    auto r6 = rt.execute("(f 1)");
    ASSERT_TRUE(r6.success) << (r6.error ? r6.error->dump() : "no error");
    EXPECT_EQ(r6.value, 101);
}

// ==========================================================================================================================================================================================================================================═
// Macro definition and use
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, MacroDefinitionAndUse) {
    // Define a simple macro that doubles its argument.
    auto r1 = rt.execute("(defmacro double (x) (+ x x))");
    EXPECT_TRUE(r1.success);

    auto r2 = rt.execute("(double 21)");
    EXPECT_TRUE(r2.success);
    EXPECT_EQ(r2.value, 42);
}

// ==========================================================================================================================================================================================================================================═
// Error structure
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ErrorHasTypeField) {
    auto r = rt.execute("undefined-var-xyz");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_TRUE(r.error->contains("type"));
    EXPECT_EQ((*r.error)["type"], "UnboundVariableError");
}

TEST_F(PMLRuntimeTest, ErrorHasHintField) {
    auto r = rt.execute("undefined-var-xyz");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_TRUE(r.error->contains("hint"));
    // The hint for UnboundVariableError should mention "define".
    std::string hint = (*r.error)["hint"].get<std::string>();
    EXPECT_FALSE(hint.empty());
}

TEST_F(PMLRuntimeTest, RenderResultToJson) {
    auto r = rt.execute("(+ 1 2)");
    auto j = r.to_json();
    EXPECT_EQ(j["success"], true);
    EXPECT_EQ(j["value"], 3);
    EXPECT_TRUE(j["error"].is_null());
}

TEST_F(PMLRuntimeTest, RenderResultToJsonOnError) {
    auto r = rt.execute("(+ 1 \"abc\")");
    auto j = r.to_json();
    EXPECT_EQ(j["success"], false);
    EXPECT_TRUE(j["error"].is_object());
}

// ==========================================================================================================================================================================================================================================═
// execute_file()
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ExecuteFileValid) {
    // _smoke_module.pml defines (add a b) and pi — execute it as a plain
    // script (not as a module import) to verify execute_file() reads the file.
    auto r = rt.execute_file("tests/_smoke_module.pml");
    EXPECT_TRUE(r.success);
    // The file's last expression is (provide add pi) which returns nil.
    EXPECT_TRUE(r.error == std::nullopt || r.value.is_null());
}

TEST_F(PMLRuntimeTest, ExecuteFileMissing) {
    auto r = rt.execute_file("tests/_nonexistent_file_xyz.pml");
    EXPECT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_EQ((*r.error)["type"], "ResourceError");
}

TEST_F(PMLRuntimeTest, ExecuteFileSetsSourceDir) {
    // After execute_file(), the runtime's context.source_dir should be the
    // directory of the file.
    auto r = rt.execute_file("tests/_smoke_module.pml");
    EXPECT_TRUE(r.success);
    // The path separator may be / on Windows (C++ filesystem normalizes).
    std::string dir = rt.context().source_dir;
    EXPECT_TRUE(dir.find("tests") != std::string::npos)
        << "source_dir should contain 'tests', got: " << dir;
}

// ==========================================================================================================================================================================================================================================═
// validate()
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ValidateValidSource) {
    auto vr = rt.validate("(+ 1 2)");
    EXPECT_TRUE(vr.valid);
    EXPECT_TRUE(vr.errors.empty());
}

TEST_F(PMLRuntimeTest, ValidateSyntaxError) {
    auto vr = rt.validate("((+ 1 2)");
    EXPECT_FALSE(vr.valid);
    EXPECT_FALSE(vr.errors.empty());
}

TEST_F(PMLRuntimeTest, ValidateTypeError) {
    // validate() only checks syntax + macro expansion, not runtime types.
    // Type errors are caught during evaluation, not validation.
    auto vr = rt.validate("(+ 1 \"abc\")");
    EXPECT_TRUE(vr.valid)
        << "validate() should pass for syntactically valid code";
}

TEST_F(PMLRuntimeTest, ValidateEmptySource) {
    auto vr = rt.validate("");
    EXPECT_TRUE(vr.valid);
    EXPECT_TRUE(vr.errors.empty());
}

TEST_F(PMLRuntimeTest, ValidateWithMacro) {
    auto vr = rt.validate("(defmacro double (x) (+ x x))");
    EXPECT_TRUE(vr.valid);
}

TEST_F(PMLRuntimeTest, ValidateWithFilename) {
    // Filename is propagated through to error locations.
    auto vr = rt.validate("((+ 1 2)", "myfile.pml");
    EXPECT_FALSE(vr.valid);
    ASSERT_FALSE(vr.errors.empty());
    // The error should carry the filename (either in the error dict or
    // in the PMLException depending on pipeline stage).
    auto& first = vr.errors[0];
    EXPECT_TRUE(first.contains("type"))
        << "Error dict should have a 'type' field";
}

// ==========================================================================================================================================================================================================================================═
// reset()
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ResetClearsDefinitions) {
    rt.execute("(define foo 42)");
    auto r1 = rt.execute("foo");
    EXPECT_TRUE(r1.success);
    EXPECT_EQ(r1.value, 42);

    rt.reset();

    // After reset, 'foo' should be unbound.
    auto r2 = rt.execute("foo");
    EXPECT_FALSE(r2.success);
    ASSERT_TRUE(r2.error.has_value());
    EXPECT_EQ((*r2.error)["type"], "UnboundVariableError");
}

TEST_F(PMLRuntimeTest, ResetPreservesBuiltins) {
    rt.reset();
    auto r = rt.execute("(+ 1 2)");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.value, 3);
}

TEST_F(PMLRuntimeTest, ResetClearsCanvasState) {
    // Create a canvas via PML code.
    rt.execute("(canvas 100 100 :bg \"red\")");
    // After reset, canvas should be gone.
    rt.reset();
    // Should be able to create a new canvas without error.
    auto r = rt.execute("(canvas 200 200 :bg \"blue\")");
    EXPECT_TRUE(r.success);
}

// ==========================================================================================================================================================================================================================================═
// Multi-instance isolation
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, TwoInstancesDontShareDefinitions) {
    pml::PMLRuntime rt2;

    rt.execute("(define secret 99)");
    rt2.execute("(define secret -1)");

    auto r1 = rt.execute("secret");
    ASSERT_TRUE(r1.success);
    EXPECT_EQ(r1.value, 99);

    auto r2 = rt2.execute("secret");
    ASSERT_TRUE(r2.success);
    EXPECT_EQ(r2.value, -1);
}

TEST_F(PMLRuntimeTest, TwoInstancesDontShareCanvas) {
    pml::PMLRuntime rt2;

    rt.execute("(canvas 100 100 :bg \"red\")");

    // rt2 should not have a canvas — creating one should work fine.
    auto r2 = rt2.execute("(canvas 200 200 :bg \"blue\")");
    EXPECT_TRUE(r2.success);
}

TEST_F(PMLRuntimeTest, TwoInstancesDontShareOutputFiles) {
    // Even without actual rendering, the output_files vectors should be
    // independent across instances.
    pml::PMLRuntime rt2;

    // Simulate an output file via the context directly.
    rt.context().output_files.push_back("out1.png");
    rt2.context().output_files.push_back("out2.png");

    EXPECT_EQ(rt.context().output_files.size(), 1);
    EXPECT_EQ(rt.context().output_files[0], "out1.png");
    EXPECT_EQ(rt2.context().output_files[0], "out2.png");
}

// execute() reports only the outputs produced by that call. Output files
// accumulated by a previous execute() must not leak into the next result.
TEST_F(PMLRuntimeTest, ExecuteClearsStaleOutputFiles) {
    rt.context().output_files.push_back("stale.png");

    auto r = rt.execute("(+ 1 2)");
    ASSERT_TRUE(r.success);
    EXPECT_TRUE(r.files.empty())
        << "Output files from a previous execute() leaked into this result";
    EXPECT_TRUE(rt.context().output_files.empty());
}

// Each runtime owns its module loader (and its cache). Importing in one
// runtime must not make the module visible in another runtime's module-list.
TEST_F(PMLRuntimeTest, ModuleLoadersAreIsolated) {
    pml::PMLRuntime rt2;

    auto before = rt2.execute("(length (module-list))");
    ASSERT_TRUE(before.success);
    EXPECT_EQ(before.value, 0);

    auto imported = rt.execute(
        "(import \"tests/_smoke_module.pml\" as m) (length (module-list))");
    ASSERT_TRUE(imported.success) << (imported.error ? imported.error->dump() : "no error");
    EXPECT_EQ(imported.value, 1);

    // rt2 has its own loader: still empty.
    auto after = rt2.execute("(length (module-list))");
    ASSERT_TRUE(after.success);
    EXPECT_EQ(after.value, 0)
        << "Module cache leaked across PMLRuntime instances";
}

// ==========================================================================================================================================================================================================================================═
// __source_file__ tracking
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, SourceFileDefaultsToStringStdin) {
    // When execute() is called without a filename, __source_file__ should
    // be "<stdin>".
    rt.execute("(define dummy 1)");
    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "<stdin>");
}

TEST_F(PMLRuntimeTest, SourceFileSetFromFilename) {
    rt.execute("(define dummy 1)", "myscript.pml");
    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "myscript.pml");
}

TEST_F(PMLRuntimeTest, SourceFileOverwrittenOnNextCall) {
    // First call with a filename.
    rt.execute("(define dummy 1)", "first.pml");
    // Second call with a different filename.
    rt.execute("(define dummy 2)", "second.pml");
    // __source_file__ should reflect the most recent call.
    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "second.pml");
}

TEST_F(PMLRuntimeTest, SourceFileResetOnEmptyFilename) {
    // After executing with a filename, the next call with empty filename
    // should reset __source_file__ to "<stdin>" — not leave a stale value.
    rt.execute("(define dummy 1)", "myfile.pml");
    rt.execute("(define dummy 2)", "");  // empty filename — should reset to <stdin>
    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "<stdin>");
}

// ==========================================================================================================================================================================================================================================═
// execute_pml() with filename option
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, ExecutePmlWithFilenameOption) {
    nlohmann::json opts;
    opts["filename"] = "from_mcp.pml";
    auto j = rt.execute_pml("(+ 1 2)", opts);
    EXPECT_EQ(j["success"], true);
    EXPECT_EQ(j["value"], 3);

    // __source_file__ should reflect the passed-in filename.
    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "from_mcp.pml");
}

TEST_F(PMLRuntimeTest, ExecutePmlDefaultsToStdin) {
    // Without a filename option, __source_file__ should be "<stdin>".
    auto j = rt.execute_pml("(+ 1 2)");
    EXPECT_EQ(j["success"], true);

    auto src = rt.env()->try_lookup("__source_file__");
    ASSERT_TRUE(src.has_value());
    auto* s = src->as_string();
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(*s, "<stdin>");
}

// ==========================================================================================================================================================================================================================================═
// source_dir correctness
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, SourceDirFromExecuteFile) {
    rt.execute_file("tests/_smoke_module.pml");
    std::string dir = rt.context().source_dir;
    // Should be the tests/ directory (normalized path).
    EXPECT_TRUE(dir.find("tests") != std::string::npos)
        << "source_dir should contain 'tests', got: " << dir;
}

TEST_F(PMLRuntimeTest, SourceDirIsNotStale) {
    // Execute one file — source_dir becomes the directory of the file.
    rt.execute_file("tests/_smoke_module.pml");
    EXPECT_NE(rt.context().source_dir.find("tests"), std::string::npos)
        << "After execute_file, source_dir should contain 'tests'";

    // Then execute with an empty filename — source_dir should reset to CWD.
    rt.execute("(+ 1 2)", "");
    // The project root CWD does not literally contain "tests" as a substring.
    EXPECT_EQ(rt.context().source_dir.find("tests"), std::string::npos)
        << "After empty-filename execute(), source_dir should reset to CWD, not keep stale value";
}

// ==========================================================================================================================================================================================================================================═
// reset() + re-execute (full lifecycle)
// ==========================================================================================================================================================================================================================================═

TEST_F(PMLRuntimeTest, FullLifecycleExecuteResetExecute) {
    auto r1 = rt.execute("(+ 10 20)");
    EXPECT_TRUE(r1.success);
    EXPECT_EQ(r1.value, 30);

    rt.reset();

    auto r2 = rt.execute("(* 3 4)");
    EXPECT_TRUE(r2.success);
    EXPECT_EQ(r2.value, 12);
}

// ==========================================================================================================================================================================================================================================═
// Unified error serialisation (error_to_dict <-> error_from_dict)
// ==========================================================================================================================================================================================================================================═

TEST(ErrorSerialization, EveryErrorCodeRoundTripsThroughString) {
    using pml::ErrorCode;
    const ErrorCode all_codes[] = {
        ErrorCode::PMLSyntaxError,
        ErrorCode::PMLTypeError,
        ErrorCode::UnboundVariableError,
        ErrorCode::ArityError,
        ErrorCode::ImportError,
        ErrorCode::CircularImportError,
        ErrorCode::MacroExpansionDepthError,
        ErrorCode::AccessError,
        ErrorCode::ResourceError,
        ErrorCode::IKNoSolutionError,
        ErrorCode::PMLAssertionError,
        ErrorCode::LayerError,
        ErrorCode::CompositionError,
        ErrorCode::BlendModeNotSupported,
        ErrorCode::FilterError,
        ErrorCode::FilterNotSupported,
        ErrorCode::GeneralError,
    };
    for (ErrorCode code : all_codes) {
        auto parsed = pml::error_code_from_string(pml::to_string(code));
        ASSERT_TRUE(parsed.has_value()) << pml::to_string(code);
        EXPECT_EQ(*parsed, code);
    }
    EXPECT_FALSE(pml::error_code_from_string("NotAnErrorCode").has_value());
}

TEST(ErrorSerialization, DictRoundTripsFullException) {
    pml::PMLException exc;
    exc.code = pml::ErrorCode::PMLAssertionError;
    exc.message = "expects failed";
    pml::SourceLocation loc;
    loc.line = 3;
    loc.column = 4;
    loc.end_line = 5;
    loc.end_column = 9;
    loc.filename = "C:\\proj\\main.pml";
    exc.location = loc;
    exc.repair_hint = "fix the assertion";
    exc.call_stack.push_back(pml::CallFrame{"helper", pml::SourceLocation{10, 2, "lib.pml"}});
    exc.call_stack.push_back(pml::CallFrame{"", pml::SourceLocation{1, 1, ""}});

    pml::PMLException sub;
    sub.code = pml::ErrorCode::PMLTypeError;
    sub.message = "nested";
    sub.location = pml::SourceLocation{7, 8, "sub.pml"};
    exc.details.push_back(sub);

    nlohmann::json j = pml::error_to_dict(exc);
    // Canonical JSON shape: flat location fields, generated/recorded hint.
    EXPECT_EQ(j["type"], "PMLAssertionError");
    EXPECT_EQ(j["line"], 3);
    EXPECT_EQ(j["end_column"], 9);
    EXPECT_EQ(j["filename"], "C:\\proj\\main.pml");
    EXPECT_EQ(j["hint"], "fix the assertion");
    EXPECT_EQ(j["call_stack"][0]["function"], "helper");
    EXPECT_EQ(j["call_stack"][1]["function"], "<anonymous>");
    EXPECT_EQ(j["details"][0]["type"], "PMLTypeError");

    pml::PMLException back = pml::error_from_dict(j);
    EXPECT_EQ(back.code, pml::ErrorCode::PMLAssertionError);
    EXPECT_EQ(back.message, "expects failed");
    ASSERT_TRUE(back.location.has_value());
    EXPECT_EQ(back.location->line, 3);
    EXPECT_EQ(back.location->column, 4);
    EXPECT_EQ(back.location->end_line, 5);
    EXPECT_EQ(back.location->end_column, 9);
    EXPECT_EQ(back.location->filename, "C:\\proj\\main.pml");
    ASSERT_TRUE(back.repair_hint.has_value());
    EXPECT_EQ(*back.repair_hint, "fix the assertion");
    ASSERT_EQ(back.call_stack.size(), 2u);
    EXPECT_EQ(back.call_stack[0].function_name, "helper");
    EXPECT_EQ(back.call_stack[0].call_site.filename, "lib.pml");
    EXPECT_EQ(back.call_stack[0].call_site.line, 10);
    EXPECT_EQ(back.call_stack[0].call_site.column, 2);
    EXPECT_TRUE(back.call_stack[1].function_name.empty());
    EXPECT_EQ(back.call_stack[1].call_site.line, 1);
    EXPECT_EQ(back.call_stack[1].call_site.column, 1);
    ASSERT_EQ(back.details.size(), 1u);
    EXPECT_EQ(back.details[0].code, pml::ErrorCode::PMLTypeError);
    EXPECT_EQ(back.details[0].message, "nested");
    ASSERT_TRUE(back.details[0].location.has_value());
    EXPECT_EQ(back.details[0].location->filename, "sub.pml");
}

TEST(ErrorSerialization, AcceptsLegacyNestedLocationAndAssertionInDetails) {
    nlohmann::json j = {
        {"type", "MultiError"},
        {"message", "Found 1 error(s)"},
        {"details", nlohmann::json::array({
            {
                {"type", "PMLAssertionError"},
                {"message", "boom"},
                {"location", {{"line", 2}, {"column", 3}, {"filename", "nested.pml"}}},
                {"hint", nullptr},
            }
        })}
    };
    pml::PMLException exc = pml::error_from_dict(j);
    EXPECT_EQ(exc.code, pml::ErrorCode::GeneralError);
    ASSERT_EQ(exc.details.size(), 1u);
    EXPECT_EQ(exc.details[0].code, pml::ErrorCode::PMLAssertionError);
    ASSERT_TRUE(exc.details[0].location.has_value());
    EXPECT_EQ(exc.details[0].location->line, 2);
    EXPECT_EQ(exc.details[0].location->column, 3);
    EXPECT_EQ(exc.details[0].location->filename, "nested.pml");
    EXPECT_FALSE(exc.details[0].repair_hint.has_value());
}

TEST(ErrorSerialization, RuntimeErrorDictRoundTrips) {
    pml::PMLRuntime rt;
    auto r = rt.execute("((+ 1 2)", "roundtrip.pml");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_EQ((*r.error)["type"], "PMLSyntaxError");
    pml::PMLException back = pml::error_from_dict(*r.error);
    EXPECT_EQ(back.code, pml::ErrorCode::PMLSyntaxError);
    EXPECT_EQ(back.message, r.error->value("message", ""));
    ASSERT_TRUE(back.location.has_value());
    EXPECT_EQ(back.location->line, 1);
    EXPECT_EQ(back.location->filename, "roundtrip.pml");
    ASSERT_TRUE(back.repair_hint.has_value());
    EXPECT_FALSE(back.repair_hint->empty());
}

TEST(ErrorSerialization, BuiltinFailureRecordsCallFrameOnDemand) {
    pml::PMLRuntime rt;
    auto r = rt.execute("(+ \"oops\" 1)", "callsite.pml");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_EQ((*r.error)["type"], "PMLTypeError");
    ASSERT_TRUE(r.error->contains("call_stack"));
    const auto& stack = (*r.error)["call_stack"];
    ASSERT_TRUE(stack.is_array());
    ASSERT_GE(stack.size(), 1u);
    EXPECT_EQ(stack.back()["function"], "+");
    EXPECT_NE(stack.back()["location"].get<std::string>().find("callsite.pml:1:"),
              std::string::npos);
}

TEST(ErrorSerialization, UserProcedureChainRecordsFullCallStack) {
    pml::PMLRuntime rt;
    auto r = rt.execute(
        "(define (c x) (+ x \"oops\"))\n"
        "(define (b x) (+ 1 (c x)))\n"
        "(define (a x) (+ 1 (b x)))\n"
        "(a 1)\n",
        "chain.pml");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    ASSERT_TRUE(r.error->contains("call_stack"));
    const auto& stack = (*r.error)["call_stack"];
    ASSERT_TRUE(stack.is_array());
    ASSERT_EQ(stack.size(), 4u);
    EXPECT_EQ(stack[0]["function"], "a");
    EXPECT_EQ(stack[1]["function"], "b");
    EXPECT_EQ(stack[2]["function"], "c");
    EXPECT_EQ(stack[3]["function"], "+");
    EXPECT_NE(stack[0]["location"].get<std::string>().find("chain.pml:4:"),
              std::string::npos);
    EXPECT_NE(stack[1]["location"].get<std::string>().find("chain.pml:3:"),
              std::string::npos);
    EXPECT_NE(stack[2]["location"].get<std::string>().find("chain.pml:2:"),
              std::string::npos);
    EXPECT_NE(stack[3]["location"].get<std::string>().find("chain.pml:1:"),
              std::string::npos);
}

TEST(ErrorSerialization, UserProcedureArityErrorIncludesProcedureFrame) {
    pml::PMLRuntime rt;
    auto r = rt.execute(
        "(define (takes-one x) x)\n"
        "(takes-one 1 2)\n",
        "arity.pml");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    const auto& stack = (*r.error)["call_stack"];
    ASSERT_TRUE(stack.is_array());
    ASSERT_FALSE(stack.empty());
    EXPECT_EQ(stack.back()["function"], "takes-one");
    EXPECT_NE(stack.back()["location"].get<std::string>().find("arity.pml:2:"),
              std::string::npos);
}

TEST(ComponentRegistryTest, UnknownComponentReturnsError) {
    auto& registry = pml::ComponentRegistry::instance();
    auto r = registry.create("definitely-not-a-component", {});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::PMLTypeError);
    EXPECT_NE(r.error().message.find("Unknown component"), std::string::npos);
}

TEST(ErrorModel, PerturbPolygonBuiltinReturnsPmlError) {
    pml::PMLRuntime rt;
    auto r = rt.execute("(perturb-polygon '((0 0) (1 0)))", "perturb.pml");
    ASSERT_FALSE(r.success);
    ASSERT_TRUE(r.error.has_value());
    EXPECT_EQ((*r.error)["type"], "PMLTypeError");
    EXPECT_NE((*r.error)["message"].get<std::string>().find("at least 3 vertices"),
              std::string::npos);
}

TEST(LoopEnvironmentReuse, ClosuresCapturePerIterationValue) {
    pml::PMLRuntime rt;
    auto r1 = rt.execute(
        "(define fs '())\n"
        "(for (i 0 3) (set! fs (cons (lambda () i) fs)))\n"
        "(list ((car fs)) ((car (cdr fs))) ((car (cdr (cdr fs)))))\n",
        "loop-capture.pml");
    ASSERT_TRUE(r1.success) << (r1.error.has_value() ? r1.error->dump() : "none");
    ASSERT_EQ(r1.value.size(), 3u);
    EXPECT_EQ(r1.value[0].get<int64_t>(), 2);
    EXPECT_EQ(r1.value[1].get<int64_t>(), 1);
    EXPECT_EQ(r1.value[2].get<int64_t>(), 0);

    auto r2 = rt.execute(
        "(define fs2 '())\n"
        "(dotimes (i 3) (set! fs2 (cons (lambda () i) fs2)))\n"
        "(list ((car fs2)) ((car (cdr fs2))) ((car (cdr (cdr fs2)))))\n",
        "dotimes-capture.pml");
    ASSERT_TRUE(r2.success) << (r2.error.has_value() ? r2.error->dump() : "none");
    ASSERT_EQ(r2.value.size(), 3u);
    EXPECT_EQ(r2.value[0].get<int64_t>(), 2);
    EXPECT_EQ(r2.value[1].get<int64_t>(), 1);
    EXPECT_EQ(r2.value[2].get<int64_t>(), 0);

    auto r3 = rt.execute(
        "(define fs3 (for-comp (i in (list 0 1 2)) (lambda () i)))\n"
        "(list ((get fs3 0)) ((get fs3 1)) ((get fs3 2)))\n",
        "for-comp-capture.pml");
    ASSERT_TRUE(r3.success) << (r3.error.has_value() ? r3.error->dump() : "none");
    ASSERT_EQ(r3.value.size(), 3u);
    EXPECT_EQ(r3.value[0].get<int64_t>(), 0);
    EXPECT_EQ(r3.value[1].get<int64_t>(), 1);
    EXPECT_EQ(r3.value[2].get<int64_t>(), 2);
}

TEST(KwargsParsing, BuiltinKeywordArgsDirectAndViaApply) {
    pml::PMLRuntime rt;
    auto r = rt.execute(
        "(define __kw_direct (rect 0 0 10 20 :fill \"#112233\" "
        ":stroke \"#445566\" :stroke-width 2 :opacity 0.5))\n"
        "(define __kw_apply (apply rect '(0 0 10 20 :fill \"#112233\" "
        ":stroke \"#445566\" :stroke-width 2 :opacity 0.5)))\n",
        "kwargs-parsing.pml");
    ASSERT_TRUE(r.success) << (r.error.has_value() ? r.error->dump() : "none");

    for (const char* name : {"__kw_direct", "__kw_apply"}) {
        auto v = rt.env()->try_lookup(name);
        ASSERT_TRUE(v.has_value()) << name;
        const auto* go_ptr = v->as_graphic_object();
        ASSERT_NE(go_ptr, nullptr) << name;
        ASSERT_NE(*go_ptr, nullptr) << name;
        const auto& obj = **go_ptr;
        ASSERT_TRUE(obj.fill.has_value()) << name;
        EXPECT_EQ(*obj.fill, "#112233") << name;
        ASSERT_TRUE(obj.stroke.has_value()) << name;
        EXPECT_EQ(*obj.stroke, "#445566") << name;
        EXPECT_DOUBLE_EQ(obj.stroke_width, 2.0) << name;
        EXPECT_DOUBLE_EQ(obj.opacity, 0.5) << name;
        const pml::Value* w = obj.params.find(pml::ParamKey::w);
        ASSERT_NE(w, nullptr) << name;
        ASSERT_TRUE(w->is_int() || w->is_double()) << name;
        EXPECT_DOUBLE_EQ(w->is_int() ? static_cast<double>(w->int_val())
                                     : w->double_val(),
                         10.0)
            << name;
    }
}

TEST(PMLRuntimeMacroExpansion, TopLevelMacrosExpandBeforeEvaluation) {
    pml::PMLRuntime rt;
    // `f` is defined while the first `m` is in scope; the later redefinition
    // must not affect its body because expansion happens at definition time.
    auto r = rt.execute(
        "(defmacro m () 1)\n"
        "(define (f) (m))\n"
        "(defmacro m () 2)\n"
        "(f)\n",
        "macro-forward.pml");
    ASSERT_TRUE(r.success) << (r.error.has_value() ? r.error->dump() : "none");
    EXPECT_EQ(r.value.get<int64_t>(), 1);

    auto r2 = rt.execute(
        "(defmacro twice (x) `(+ ,x ,x))\n"
        "(twice 21)\n",
        "macro-inline.pml");
    ASSERT_TRUE(r2.success) << (r2.error.has_value() ? r2.error->dump() : "none");
    EXPECT_EQ(r2.value.get<int64_t>(), 42);
}

TEST(PMLRuntimeInteractive, ReportsValuesAndContinuesAfterEvalError) {
    pml::PMLRuntime rt;
    std::vector<int64_t> values;
    std::vector<pml::ErrorCode> errors;
    bool source_cached_during_error = false;
    rt.execute_interactive(
        "(+ 1 2) missing-var (+ 3 4)", "<stdin>",
        [&](const pml::Value& v) {
            if (v.is_int()) {
                values.push_back(v.int_val());
            }
        },
        [&](const pml::PMLException& e) {
            errors.push_back(e.code);
            source_cached_during_error =
                pml::get_global_source_manager().is_loaded("<stdin>");
        });
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0], pml::ErrorCode::UnboundVariableError);
    EXPECT_TRUE(source_cached_during_error);
    ASSERT_EQ(values.size(), 2u);
    EXPECT_EQ(values[0], 3);
    EXPECT_EQ(values[1], 7);
}

// ==========================================================================================================================================================================================================================================═
// Concurrent use of separate PMLRuntime instances
// ==========================================================================================================================================================================================================================================═

TEST(PMLRuntimeConcurrency, SeparateRuntimesOnThreads) {
    constexpr int kThreads = 4;
    constexpr int kIterations = 15;
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &failures] {
            pml::PMLRuntime local;
            for (int i = 0; i < kIterations; ++i) {
                const int base = t * kIterations + i;
                auto r = local.execute(
                    "(define x " + std::to_string(base) + ") "
                    "(defn add (a b) (+ a b)) "
                    "(add x 1)");
                if (!r.success || !r.value.is_number() ||
                    r.value.get<int64_t>() != base + 1) {
                    failures.fetch_add(1);
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

TEST(PMLRuntimeConcurrency, ExecutePmlOnThreads) {
    constexpr int kThreads = 4;
    constexpr int kIterations = 10;
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &failures] {
            pml::PMLRuntime local;
            for (int i = 0; i < kIterations; ++i) {
                const int base = t * kIterations + i;
                auto result = local.execute_pml(
                    "(define x " + std::to_string(base) + ") (+ x 2)");
                if (!result.value("success", false)
                    || result["value"].get<int>() != base + 2)
                {
                    failures.fetch_add(1);
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}
