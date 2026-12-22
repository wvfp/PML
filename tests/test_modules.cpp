// tests/test_modules.cpp — Tests for macros, module system, letrec, higher-order fns
//
// Uses the test helper at tests/test_helpers.h which provides:
//   pml::test::eval(source, env), pml::test::eval_int(source, env),
//   pml::test::eval_bool(source, env), pml::test::eval_string(source, env),
//   pml::test::make_env()

#include <gtest/gtest.h>
#include "test_helpers.h"
#include "pml/api/context.h"
#include "pml/module/module_loader.h"

#include <string>

// ==========================================================================================================================================================================================================================================═
// Macro tests — (defmacro name (params) body...)
//
// The macro body is a template: parameters are textually substituted with
// unevaluated argument expressions, then the result is evaluated.
// ==========================================================================================================================================================================================================================================═

TEST(Macros, SimpleMacro) {
    // A simple when-style macro: body (if cond body) becomes (if #t 42)
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-when (cond body) (if cond body))"
        "  (my-when #t 42))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->int_val(), 42);
}

TEST(Macros, SimpleMacroFalseCondition) {
    // A macro that falls back to #f on false condition.
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-when (cond body) (if cond body #f))"
        "  (my-when #f 42))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    // When condition is false, should return #f (bool false)
    EXPECT_TRUE(r->is_bool());
    if (r->is_bool()) {
        EXPECT_FALSE(r->bool_val());
    }
}

TEST(Macros, MultiParamMacro) {
    // (my-and a b) → (if a b #f)
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-and (a b) (if a b #f))"
        "  (my-and #t #t))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_TRUE(r->bool_val());
}

TEST(Macros, MultiParamMacroFalse) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-and (a b) (if a b #f))"
        "  (my-and #t #f))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_FALSE(r->bool_val());
}

TEST(Macros, CodeGeneratingMacro) {
    // (square x) → (* x x)
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (defmacro square (x) (* x x))"
        "  (square 5))",
        env);
    EXPECT_EQ(r, 25);
}

TEST(Macros, CodeGeneratingMacroWithExpression) {
    // The macro should work with sub-expressions too
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (defmacro square (x) (* x x))"
        "  (square (+ 2 3)))",
        env);
    EXPECT_EQ(r, 25);
}

TEST(Macros, RestParams) {
    // Macro with rest params: args collects all remaining args as a list
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-list (. args) args)"
        "  (my-list 1 2 3))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    // Result should be a list (1 2 3)
    EXPECT_TRUE(pml::is_list(*r));
    auto vl = *r->as_list();
    ASSERT_NE(vl, nullptr);
    EXPECT_EQ(vl->elements.size(), 3u);
    EXPECT_EQ(vl->elements[0].int_val(), 1);
    EXPECT_EQ(vl->elements[1].int_val(), 2);
    EXPECT_EQ(vl->elements[2].int_val(), 3);
}

TEST(Macros, NestedMacroUsage) {
    // Define one macro, then use it inside another macro's expansion
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (defmacro double (x) (* 2 x))"
        "  (defmacro quadruple (x) (double (double x)))"
        "  (quadruple 3))",
        env);
    EXPECT_EQ(r, 12);
}

TEST(Macros, MacroUsedInDefine) {
    // Define a macro, then use it inside a function definition
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (defmacro square (x) (* x x))"
        "  (define (sum-of-squares a b) (+ (square a) (square b)))"
        "  (sum-of-squares 3 4))",
        env);
    EXPECT_EQ(r, 25);
}

TEST(Macros, MacroWithLetBinding) {
    // Macro that introduces a local binding used only inside the macro body.
    // With hygienic expansion the introduced `temp` is renamed so it does not
    // capture identifiers from the call site.
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (defmacro with-temp (val expr) (let ((temp val)) (+ temp expr)))"
        "  (with-temp 10 5))",
        env);
    EXPECT_EQ(r, 15);
}

// ==========================================================================================================================================================================================================================================═
// Gensym tests
// ==========================================================================================================================================================================================================================================═

TEST(Gensym, ReturnsUniqueSymbol) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(gensym)", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_TRUE(pml::is_symbol(*r));
}

TEST(Gensym, TwoCallsReturnDifferentSymbols) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(list (gensym) (gensym))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_TRUE(pml::is_list(*r));
    auto vl = *r->as_list();
    ASSERT_NE(vl, nullptr);
    ASSERT_EQ(vl->elements.size(), 2u);

    auto& sym1 = *vl->elements[0].as_symbol();
    auto& sym2 = *vl->elements[1].as_symbol();
    EXPECT_NE(sym1, sym2);
}

TEST(Gensym, CustomPrefix) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(gensym \"tmp\")", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_TRUE(pml::is_symbol(*r));
    auto& sym = *r->as_symbol();
    // Should start with the custom prefix
    EXPECT_EQ(sym.name.substr(0, 3), "tmp");
}

TEST(Gensym, SharesCounterWithHygienicRenaming) {
    // Bump the shared counter past any private counter would have reached.
    uint64_t before = 0;
    for (int i = 0; i < 100000; ++i) {
        before = pml::next_gensym_id();
    }
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(gensym)", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    auto& sym = *r->as_symbol();
    ASSERT_TRUE(sym.id.has_value());
    EXPECT_GT(*sym.id, before);
}

TEST(Gensym, DifferentNamesWithSameIdAreNotEqual) {
    pml::Symbol a("a", 0);
    pml::Symbol b("b", 0);
    EXPECT_FALSE(a == b);
    EXPECT_NE(a, b);
}

// ==========================================================================================================================================================================═
// Symbol interning tests
// ==========================================================================================================================================================================═

TEST(SymbolInterning, ReturnsCanonicalIds) {
    auto a = pml::Symbol::interned("interned-alpha");
    auto b = pml::Symbol::interned("interned-alpha");
    auto c = pml::Symbol::interned("interned-beta");
    ASSERT_TRUE(a.id.has_value());
    ASSERT_TRUE(b.id.has_value());
    ASSERT_TRUE(c.id.has_value());
    EXPECT_TRUE(a.is_interned());
    EXPECT_EQ(*a.id, *b.id);
    EXPECT_EQ(a, b);
    EXPECT_NE(*a.id, *c.id);
    EXPECT_NE(a, c);
    // An interned symbol still equals an equivalent non-interned one by name.
    EXPECT_EQ(a, pml::Symbol("interned-alpha"));
    // Non-interned symbols retain the gensym-style id+name semantics.
    EXPECT_FALSE(pml::Symbol("a", 5).is_interned());
    EXPECT_NE(pml::Symbol("a", 5), pml::Symbol("b", 5));
}

TEST(SymbolInterning, ParserAndStringToSymbolUseInternTable) {
    auto env = pml::test::make_env();
    auto parsed = pml::test::parse("(foo bar foo)");
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 1u);
    const auto* elems = pml::get_list((*parsed)[0]);
    ASSERT_NE(elems, nullptr);
    ASSERT_EQ(elems->size(), 3u);
    const auto& s0 = std::get<pml::Symbol>((*elems)[0]);
    const auto& s1 = std::get<pml::Symbol>((*elems)[1]);
    const auto& s2 = std::get<pml::Symbol>((*elems)[2]);
    EXPECT_TRUE(s0.is_interned());
    EXPECT_EQ(*s0.id, *s2.id);
    EXPECT_NE(*s0.id, *s1.id);

    auto runtime = pml::test::eval("(string->symbol \"foo\")", env);
    ASSERT_TRUE(runtime.has_value());
    const auto* rt_sym = runtime->as_symbol();
    ASSERT_NE(rt_sym, nullptr);
    EXPECT_TRUE(rt_sym->is_interned());
    EXPECT_EQ(*rt_sym->id, *s0.id);
}

// ==========================================================================================================================================================================================================================================═
// Assert tests
// ==========================================================================================================================================================================================================================================═

TEST(Assert, TrueAssertionSucceeds) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(assert #t)", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    // assert returns #t on success
    EXPECT_TRUE(r->bool_val());
}

TEST(Assert, FalseAssertionFails) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(assert #f)", env);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::PMLAssertionError);
}

TEST(Assert, AssertionWithExpression) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(assert (= 1 1))", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_TRUE(r->bool_val());
}

TEST(Assert, FalseAssertionWithExpression) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(assert (= 1 2))", env);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::PMLAssertionError);
}

TEST(Assert, FalseAssertionUsesCustomMessage) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval("(assert #f \"x must be positive\")", env);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, pml::ErrorCode::PMLAssertionError);
    EXPECT_EQ(r.error().message, "x must be positive");
}

// ==========================================================================================================================================================================================================================================═
// Macroexpand tests
// ==========================================================================================================================================================================================================================================═

TEST(Macroexpand, ReturnsExpandedForm) {
    auto env = pml::test::make_env();
    // macroexpand returns the form (as a Value); for a non-macro call
    // it should return the form as-is
    auto r = pml::test::eval("(macroexpand (+ 1 2))", env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    // The result should be a list
    EXPECT_TRUE(pml::is_list(*r));
}

TEST(Macroexpand, ExpandsMacroCall) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-when (cond body) (if cond body))"
        "  (macroexpand (my-when #t 42)))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_TRUE(pml::is_list(*r));
    auto vl = *r->as_list();
    ASSERT_NE(vl, nullptr);
    ASSERT_EQ(vl->elements.size(), 3u);
    ASSERT_TRUE(pml::is_symbol(vl->elements[0]));
    EXPECT_EQ(vl->elements[0].as_symbol()->name, "if");
    EXPECT_TRUE(vl->elements[1].is_bool());
    EXPECT_TRUE(vl->elements[1].bool_val());
    EXPECT_EQ(vl->elements[2].int_val(), 42);
}

TEST(Macroexpand, AcceptsQuotedForm) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (defmacro my-inc (x) (+ x 1))"
        "  (macroexpand '(my-inc 5)))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    ASSERT_TRUE(pml::is_list(*r));
    auto vl = *r->as_list();
    ASSERT_NE(vl, nullptr);
    ASSERT_EQ(vl->elements.size(), 3u);
    ASSERT_TRUE(pml::is_symbol(vl->elements[0]));
    EXPECT_EQ(vl->elements[0].as_symbol()->name, "+");
    EXPECT_EQ(vl->elements[1].int_val(), 5);
    EXPECT_EQ(vl->elements[2].int_val(), 1);
}

// ==========================================================================================================================================================================================================================================═
// Provide / module system tests
// ==========================================================================================================================================================================================================================================═

TEST(Provide, MarksSymbolsAsExported) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(begin"
        "  (define x 10)"
        "  (define y 20)"
        "  (provide x y))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;

    // Check that the environment's exports set contains x and y
    EXPECT_TRUE(env->exports.count("x") > 0);
    EXPECT_TRUE(env->exports.count("y") > 0);
    EXPECT_FALSE(env->exports.count("z") > 0);
}

TEST(Provide, DoesNotAffectBinding) {
    // provide should mark exports but not change the bindings
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define secret 42)"
        "  (provide secret)"
        "  secret)",
        env);
    EXPECT_EQ(r, 42);
}

TEST(Module, ModuleClassGetExported) {
    // Test Module::get() for exported symbols
    auto inner_env = pml::test::make_env();
    inner_env->define("foo", pml::Value(int64_t(100)));
    inner_env->define("bar", pml::Value(int64_t(200)));
    inner_env->exports.insert("foo");

    auto mod = std::make_shared<pml::Module>(
        "test-mod", inner_env, inner_env->exports);

    // foo is exported — should succeed
    auto foo_result = mod->get("foo");
    ASSERT_TRUE(foo_result.has_value());
    EXPECT_EQ(foo_result->int_val(), 100);

    // bar is not exported — should fail with AccessError
    auto bar_result = mod->get("bar");
    EXPECT_FALSE(bar_result.has_value());
}

TEST(Module, ModuleHasCheck) {
    auto inner_env = pml::test::make_env();
    inner_env->define("exported-fn", pml::Value(int64_t(1)));
    inner_env->exports.insert("exported-fn");

    auto mod = std::make_shared<pml::Module>(
        "test-mod", inner_env, inner_env->exports);

    EXPECT_TRUE(mod->has("exported-fn"));
    EXPECT_FALSE(mod->has("private-fn"));
}

// ==========================================================================================================================================================================================================================================═
// Letrec tests
// ==========================================================================================================================================================================================================================================═

TEST(Letrec, MutualRecursion) {
    // Classic even?/odd? mutual recursion
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(letrec"
        "  ((even? (lambda (n) (if (= n 0) #t (odd? (- n 1)))))"
        "   (odd?  (lambda (n) (if (= n 0) #f (even? (- n 1))))))"
        "  (even? 4))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_TRUE(r->bool_val());
}

TEST(Letrec, MutualRecursionOdd) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval(
        "(letrec"
        "  ((even? (lambda (n) (if (= n 0) #t (odd? (- n 1)))))"
        "   (odd?  (lambda (n) (if (= n 0) #f (even? (- n 1))))))"
        "  (odd? 5))",
        env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_TRUE(r->bool_val());
}

TEST(Letrec, SelfRecursiveFunction) {
    // Factorial via letrec
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(letrec"
        "  ((fact (lambda (n) (if (= n 0) 1 (* n (fact (- n 1)))))))"
        "  (fact 6))",
        env);
    EXPECT_EQ(r, 720);
}

// ==========================================================================================================================================================================================================================================═
// Higher-order function tests
// ==========================================================================================================================================================================================================================================═

TEST(HigherOrder, PassFunctionAsArgument) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define (apply-twice f x) (f (f x)))"
        "  (define (inc n) (+ n 1))"
        "  (apply-twice inc 5))",
        env);
    EXPECT_EQ(r, 7);
}

TEST(HigherOrder, ReturnFunctionFromFunction) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define (make-adder n) (lambda (x) (+ n x)))"
        "  (define add5 (make-adder 5))"
        "  (add5 10))",
        env);
    EXPECT_EQ(r, 15);
}

TEST(HigherOrder, ClosureOverMutableState) {
    // Closure that captures and mutates a variable
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define counter 0)"
        "  (define (tick) (begin (set! counter (+ counter 1)) counter))"
        "  (tick)"
        "  (tick)"
        "  (tick))",
        env);
    EXPECT_EQ(r, 3);
}

TEST(HigherOrder, ComposeFunctions) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define (compose f g) (lambda (x) (f (g x))))"
        "  (define (double x) (* x 2))"
        "  (define (inc x) (+ x 1))"
        "  (define double-then-inc (compose inc double))"
        "  (double-then-inc 5))",
        env);
    // double(5) = 10, inc(10) = 11
    EXPECT_EQ(r, 11);
}

// ==========================================================================================================================================================================================================================================═
// Begin — multiple return values
// ==========================================================================================================================================================================================================================================═

TEST(Begin, ReturnsLastExpression) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin 1 2 3 4 5)",
        env);
    EXPECT_EQ(r, 5);
}

TEST(Begin, SideEffectsInSequence) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define x 0)"
        "  (set! x (+ x 1))"
        "  (set! x (+ x 10))"
        "  x)",
        env);
    EXPECT_EQ(r, 11);
}

TEST(Begin, NestedBegin) {
    auto env = pml::test::make_env();
    auto r = pml::test::eval_int(
        "(begin"
        "  (define a 1)"
        "  (begin"
        "    (define b 2)"
        "    (+ a b)))",
        env);
    EXPECT_EQ(r, 3);
}

// ==========================================================================================================================================================================================================================================═
// Import path resolution
// ==========================================================================================================================================================================================================================================═

#include <chrono>
#include <filesystem>
#include <fstream>

// A relative import must resolve against the importing file's directory,
// NOT the current working directory. Place two same-named modules and verify
// the one next to the importer wins. Uses a unique temp dir and restores cwd.
TEST(ModuleResolution, ImporterDirectoryBeatsCwd) {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() /
                          ("pml_import_test_" + std::to_string(
                              std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path cwd_dir = root / "cwd";
    const fs::path imp_dir = root / "importer";
    fs::create_directories(cwd_dir);
    fs::create_directories(imp_dir);

    auto write = [](const fs::path& p, const std::string& value) {
        std::ofstream out(p);
        out << "(define source-tag \"" << value << "\") (provide source-tag)\n";
    };
    write(cwd_dir / "helper.pml", "from-cwd");
    write(imp_dir / "helper.pml", "from-importer-dir");

    const fs::path old_cwd = fs::current_path();
    fs::current_path(cwd_dir);  // cwd contains the WRONG module

    auto env = pml::test::make_env();
    pml::ModuleLoader loader(env);
    auto mod = loader.load("helper.pml", (imp_dir / "main.pml").string());

    fs::current_path(old_cwd);  // restore before assertions
    std::error_code ec;
    fs::remove_all(root, ec);

    ASSERT_TRUE(mod.has_value()) << "import failed";
    auto tag = (*mod)->get("source-tag");
    ASSERT_TRUE(tag.has_value());
    EXPECT_EQ(std::string(*tag->as_string()), "from-importer-dir");
}

// ==========================================================================================================================================================================================================================================═
// Module cache invalidation (watch-mode support)
// ==========================================================================================================================================================================================================================================═

namespace {

struct TempModuleDir {
    std::filesystem::path root;

    TempModuleDir() {
        root = std::filesystem::temp_directory_path() /
               ("pml_reload_test_" + std::to_string(
                   std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
    }

    ~TempModuleDir() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }

    void write(const std::filesystem::path& rel, const std::string& content) {
        const auto path = root / rel;
        std::error_code dir_ec;
        std::filesystem::create_directories(path.parent_path(), dir_ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
        out.close();
        // Bump mtime explicitly so reload checks don't depend on filesystem
        // timestamp granularity.
        std::error_code ec;
        auto old = std::filesystem::last_write_time(path, ec);
        if (!ec) {
            std::filesystem::last_write_time(path, old + std::chrono::seconds(10), ec);
        }
    }
};

}  // namespace

TEST(ModuleReload, UnchangedModuleStaysCached) {
    TempModuleDir dir;
    dir.write("helper.pml",
              "(define tag \"v1\") (provide tag)\n");

    auto env = pml::test::make_env();
    pml::PMLContext ctx;
    pml::PMLContextScope ctx_scope(ctx);
    ctx.module_loader = std::make_shared<pml::ModuleLoader>(env);
    auto& loader = *ctx.module_loader;
    const std::string main_file = (dir.root / "main.pml").string();

    auto m1 = loader.load("helper.pml", main_file);
    ASSERT_TRUE(m1.has_value());
    EXPECT_TRUE(loader.invalidate_changed().empty());
    auto m2 = loader.load("helper.pml", main_file);
    ASSERT_TRUE(m2.has_value());
    EXPECT_EQ(*m1, *m2);  // same cached Module instance
}

TEST(ModuleReload, ChangedModuleReloadsIntoFreshEnv) {
    TempModuleDir dir;
    dir.write("helper.pml",
              "(define tag \"v1\") (define old-only 1) (provide tag old-only)\n");

    auto env = pml::test::make_env();
    pml::PMLContext ctx;
    pml::PMLContextScope ctx_scope(ctx);
    ctx.module_loader = std::make_shared<pml::ModuleLoader>(env);
    auto& loader = *ctx.module_loader;
    const std::string main_file = (dir.root / "main.pml").string();

    auto m1 = loader.load("helper.pml", main_file);
    ASSERT_TRUE(m1.has_value());
    EXPECT_TRUE((*m1)->has("old-only"));

    // Rewrite the module: value changes and one export disappears.
    dir.write("helper.pml",
              "(define tag \"v2\") (provide tag)\n");

    auto removed = loader.invalidate_changed();
    ASSERT_EQ(removed.size(), 1u);
    auto m2 = loader.load("helper.pml", main_file);
    ASSERT_TRUE(m2.has_value());
    EXPECT_NE(*m1, *m2);  // reloaded, not the stale cached instance

    auto tag = (*m2)->get("tag");
    ASSERT_TRUE(tag.has_value());
    EXPECT_EQ(std::string(*tag->as_string()), "v2");

    // Old definitions do not survive: the reloaded module has a fresh env.
    EXPECT_FALSE((*m2)->has("old-only"));
    EXPECT_FALSE((*m2)->get("old-only").has_value());
    // The previously returned instance still refers to its own old env.
    EXPECT_TRUE((*m1)->has("old-only"));
}

TEST(ModuleReload, TransitiveDependentsAreInvalidated) {
    TempModuleDir dir;
    dir.write("dep.pml",
              "(define value 1) (provide value)\n");
    dir.write("mid.pml",
              "(import \"dep.pml\" as dep) (define result dep/value) (provide result)\n");

    auto env = pml::test::make_env();
    pml::PMLContext ctx;
    pml::PMLContextScope ctx_scope(ctx);
    ctx.module_loader = std::make_shared<pml::ModuleLoader>(env);
    auto& loader = *ctx.module_loader;
    const std::string main_file = (dir.root / "main.pml").string();

    auto mid1 = loader.load("mid.pml", main_file);
    ASSERT_TRUE(mid1.has_value());
    auto result1 = (*mid1)->get("result");
    ASSERT_TRUE(result1.has_value());
    EXPECT_EQ(result1->int_val(), 1);
    ASSERT_TRUE(loader.is_loaded((dir.root / "dep.pml").string())
                || loader.loaded_modules().size() == 2);

    // Only the leaf dependency changes; the importer must be invalidated too.
    dir.write("dep.pml",
              "(define value 2) (provide value)\n");

    auto removed = loader.invalidate_changed();
    EXPECT_EQ(removed.size(), 2u);

    auto mid2 = loader.load("mid.pml", main_file);
    ASSERT_TRUE(mid2.has_value());
    EXPECT_NE(*mid1, *mid2);
    auto result2 = (*mid2)->get("result");
    ASSERT_TRUE(result2.has_value());
    EXPECT_EQ(result2->int_val(), 2);
}

TEST(ModuleErrors, FailedLoadIsNotCached) {
    TempModuleDir dir;
    dir.write("broken.pml", "(define x\n");

    auto env = pml::test::make_env();
    pml::ModuleLoader loader(env);
    const std::string main_file = (dir.root / "main.pml").string();

    auto failed = loader.load("broken.pml", main_file);
    EXPECT_FALSE(failed.has_value());
    EXPECT_EQ(loader.loaded_modules().size(), 0u);

    dir.write("broken.pml", "(define x 42) (provide x)\n");
    auto retried = loader.load("broken.pml", main_file);
    ASSERT_TRUE(retried.has_value()) << (retried.error().message);
    auto x = (*retried)->get("x");
    ASSERT_TRUE(x.has_value());
    EXPECT_EQ(x->int_val(), 42);
}

TEST(ModuleErrors, MissingModuleReturnsImportError) {
    TempModuleDir dir;
    auto env = pml::test::make_env();
    pml::ModuleLoader loader(env);
    const std::string main_file = (dir.root / "main.pml").string();

    auto missing = loader.load("does-not-exist.pml", main_file);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, pml::ErrorCode::ImportError);
}

TEST(ModuleResolution, NestedRelativeImportUsesDotDot) {
    TempModuleDir dir;
    dir.write("shared/util.pml", "(define tag \"nested\") (provide tag)\n");
    dir.write("sub/entry.pml",
              "(import \"../shared/util.pml\" as util) (define result util/tag) (provide result)\n");

    auto env = pml::test::make_env();
    pml::ModuleLoader loader(env);
    const std::string main_file = (dir.root / "main.pml").string();

    auto mod = loader.load("sub/entry.pml", main_file);
    ASSERT_TRUE(mod.has_value()) << (mod.has_value() ? "" : mod.error().message);
    auto result = (*mod)->get("result");
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(std::string(*result->as_string()), "nested");
}
