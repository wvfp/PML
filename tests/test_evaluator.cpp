#include <gtest/gtest.h>
#include "test_helpers.h"
#include "pml/evaluator/bytecode.h"
#include "pml/evaluator/evaluator_internal.h"

// All pml:: types and pml::test:: helpers are fully qualified below.

// ============================================================================
// Arithmetic Operations
// ============================================================================

TEST(EvaluatorArithmetic, Addition) {
    EXPECT_EQ(pml::test::eval_int("(+ 1 2)"), 3);
}

TEST(EvaluatorArithmetic, Subtraction) {
    EXPECT_EQ(pml::test::eval_int("(- 10 3)"), 7);
}

TEST(EvaluatorArithmetic, Multiplication) {
    EXPECT_EQ(pml::test::eval_int("(* 4 5)"), 20);
}

TEST(EvaluatorArithmetic, Division) {
    // Division always returns double in PML C++ (matching Python PML behavior)
    EXPECT_DOUBLE_EQ(pml::test::eval_double("(/ 10 2)"), 5.0);
}

TEST(EvaluatorArithmetic, MultiArgAddition) {
    EXPECT_EQ(pml::test::eval_int("(+ 1 2 3)"), 6);
}

TEST(EvaluatorArithmetic, MultiArgMultiplication) {
    EXPECT_EQ(pml::test::eval_int("(* 2 3 4)"), 24);
}

// ============================================================================
// Variable Definition and Mutation
// ============================================================================

TEST(EvaluatorDefine, BasicDefine) {
    EXPECT_EQ(pml::test::eval_int("(define x 5) x"), 5);
}

TEST(EvaluatorSet, BasicSet) {
    EXPECT_EQ(pml::test::eval_int("(define x 1) (set! x 42) x"), 42);
}

// ============================================================================
// Lambda and Functions
// ============================================================================

TEST(EvaluatorLambda, BasicLambda) {
    EXPECT_EQ(pml::test::eval_int("(define f (lambda (x) (* x 2))) (f 5)"), 10);
}

TEST(EvaluatorLambda, Recursion) {
    EXPECT_EQ(pml::test::eval_int(
        "(define fact (lambda (n) (if (= n 0) 1 (* n (fact (- n 1)))))) "
        "(fact 5)"), 120);
}

TEST(EvaluatorLambda, Closure) {
    EXPECT_EQ(pml::test::eval_int(
        "(define make-adder (lambda (n) (lambda (x) (+ n x)))) "
        "(define add5 (make-adder 5)) "
        "(add5 3)"), 8);
}

// ============================================================================
// Conditionals
// ============================================================================

TEST(EvaluatorIf, TrueBranch) {
    EXPECT_EQ(pml::test::eval_string("(if #t \"yes\" \"no\")"), "yes");
}

TEST(EvaluatorIf, FalseBranch) {
    EXPECT_EQ(pml::test::eval_string("(if #f \"yes\" \"no\")"), "no");
}

TEST(EvaluatorCond, BasicCond) {
    EXPECT_EQ(pml::test::eval_int("(cond (#f 1) (#t 2))"), 2);
}

// ============================================================================
// Logical Operations
// ============================================================================

TEST(EvaluatorAnd, BothTrue) {
    EXPECT_TRUE(pml::test::eval_bool("(and #t #t)"));
}

TEST(EvaluatorAnd, OneFalse) {
    EXPECT_FALSE(pml::test::eval_bool("(and #t #f)"));
}

TEST(EvaluatorOr, OneTrue) {
    EXPECT_TRUE(pml::test::eval_bool("(or #f #t)"));
}

TEST(EvaluatorOr, BothFalse) {
    EXPECT_FALSE(pml::test::eval_bool("(or #f #f)"));
}

TEST(EvaluatorAndOr, IdentitiesAndResults) {
    EXPECT_TRUE(pml::test::eval_bool("(and)"));
    EXPECT_FALSE(pml::test::eval_bool("(or)"));
    EXPECT_EQ(pml::test::eval_int("(and #t 7)"), 7);
    // Historical PML semantics: a falsy last operand of `or` yields #f
    // (the result must actually be the boolean #f, not the falsy value 0).
    auto or_falsy = pml::test::eval("(or #f 0)");
    ASSERT_TRUE(or_falsy.has_value());
    EXPECT_TRUE(or_falsy->is_bool());
    EXPECT_FALSE(or_falsy->bool_val());
    EXPECT_EQ(pml::test::eval_int("(or #f 9)"), 9);
}

TEST(EvaluatorAndOr, TailPositionSupportsDeepRecursion) {
    // Non-tail handling of the last operand recursed through eval_to_value
    // and overflowed the C++ stack around these depths.
    EXPECT_TRUE(pml::test::eval_bool(
        "(define (count-down n)"
        "  (and #t (if (= n 0) #t (count-down (- n 1)))))"
        "(count-down 30000)"));
    EXPECT_TRUE(pml::test::eval_bool(
        "(define (count-down n)"
        "  (or #f (if (= n 0) #t (count-down (- n 1)))))"
        "(count-down 30000)"));
}

// ============================================================================
// Dispatch & environment lookup
// ============================================================================

TEST(EvaluatorDispatch, DynamicSpecialFormRegistrationInvalidatesCache) {
    auto env = pml::test::make_env();
    pml::Expr form = pml::make_list({
        pml::Expr(pml::Symbol("dyn-form")),
        pml::Expr(int64_t{1}),
        pml::Expr(int64_t{2}),
    });

    // Before registration the head resolves as an ordinary (unbound) symbol.
    auto before = pml::evaluate(form, env);
    EXPECT_FALSE(before.has_value());

    pml::register_special_form(
        "dyn-form",
        [](const pml::ArenaExprVector&, std::shared_ptr<pml::Environment>,
           pml::SourceLocation) -> pml::Result<pml::EvalResult> {
            return pml::Value(int64_t{42});
        });

    // The same AST node must re-resolve after the registry generation changes.
    auto after = pml::eval_to_value(form, env);
    ASSERT_TRUE(after.has_value());
    EXPECT_EQ(after->int_val(), 42);
}

TEST(EnvironmentLookup, TryLookupUsesAndInvalidatesVarrefCache) {
    auto parent = std::make_shared<pml::Environment>();
    parent->define("outer", pml::Value(int64_t{1}));
    auto child = parent->extend({}, {});

    auto v1 = child->try_lookup("outer");
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(v1->int_val(), 1);

    // Parent updates the same slot; the cached lexical address sees the new value.
    parent->define("outer", pml::Value(int64_t{2}));
    auto v2 = child->try_lookup("outer");
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(v2->int_val(), 2);

    // Defining a shadowing binding in the child invalidates its cache entry.
    child->define("outer", pml::Value(int64_t{3}));
    auto v3 = child->try_lookup("outer");
    ASSERT_TRUE(v3.has_value());
    EXPECT_EQ(v3->int_val(), 3);

    // An unbound lookup is not cached as a failure; later definitions resolve.
    auto fresh = parent->extend({}, {});
    EXPECT_FALSE(fresh->try_lookup("late").has_value());
    parent->define("late", pml::Value(int64_t{9}));
    auto late = fresh->try_lookup("late");
    ASSERT_TRUE(late.has_value());
    EXPECT_EQ(late->int_val(), 9);
}

// ============================================================================
// Let Bindings
// ============================================================================

TEST(EvaluatorLet, ParallelBindings) {
    EXPECT_EQ(pml::test::eval_int("(let ((x 1) (y 2)) (+ x y))"), 3);
}

TEST(EvaluatorLambda, OptionalAndKeyDefaultsSeeEarlierParams) {
    EXPECT_EQ(pml::test::eval_int(
        "(define (f a &optional (b (+ a 1)) &key (c (* b 2)))"
        "  (list a b c))"
        "(car (cdr (cdr (f 3))))"), 8);
    EXPECT_EQ(pml::test::eval_int(
        "(define (f a &optional (b (+ a 1)) &key (c (* b 2)))"
        "  (list a b c))"
        "(car (cdr (cdr (f 3 10 :c 5))))"), 5);
}

TEST(EvaluatorLoops, ReusedIterationEnvironmentDoesNotLeakBodyBindings) {
    // Each iteration must start from a clean scope: a binding introduced only
    // in the first iteration must not shadow the outer variable in the second.
    auto result = pml::test::eval(
        "(define y 100)"
        "(define result '())"
        "(for (i 0 2)"
        "  (if (= i 0) (define y 1))"
        "  (set! result (cons y result)))"
        "result");
    ASSERT_TRUE(result.has_value());
    auto list = *result->as_list();
    ASSERT_EQ(list->elements.size(), 2u);
    EXPECT_EQ(list->elements[0].int_val(), 100);
    EXPECT_EQ(list->elements[1].int_val(), 1);
}

TEST(EvaluatorLetStar, SequentialBindings) {
    EXPECT_EQ(pml::test::eval_int("(let* ((x 1) (y (+ x 1))) y)"), 2);
}

// ============================================================================
// Begin
// ============================================================================

TEST(EvaluatorBegin, ReturnsLast) {
    EXPECT_EQ(pml::test::eval_int("(begin 1 2 3)"), 3);
}

// ============================================================================
// List Operations
// ============================================================================

TEST(EvaluatorList, Car) {
    EXPECT_EQ(pml::test::eval_int("(car (list 1 2 3))"), 1);
}

TEST(EvaluatorList, Cdr) {
    auto result = pml::test::eval("(cdr (list 1 2 3))");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    EXPECT_EQ(list->elements.size(), 2);
}

TEST(EvaluatorList, Cons) {
    auto result = pml::test::eval("(cons 1 (list 2 3))");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    EXPECT_EQ(list->elements.size(), 3);
}

TEST(EvaluatorList, ListCreation) {
    auto result = pml::test::eval("(list 1 2 3)");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    EXPECT_EQ(list->elements.size(), 3);
}

TEST(EvaluatorList, Append) {
    auto result = pml::test::eval("(append (list 1 2) (list 3 4))");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    ASSERT_EQ(list->elements.size(), 4);
    EXPECT_EQ(list->elements[0].int_val(), 1);
    EXPECT_EQ(list->elements[1].int_val(), 2);
    EXPECT_EQ(list->elements[2].int_val(), 3);
    EXPECT_EQ(list->elements[3].int_val(), 4);
}

TEST(EvaluatorList, Reverse) {
    auto result = pml::test::eval("(reverse (list 1 2 3 4))");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    ASSERT_EQ(list->elements.size(), 4);
    EXPECT_EQ(list->elements[0].int_val(), 4);
    EXPECT_EQ(list->elements[1].int_val(), 3);
    EXPECT_EQ(list->elements[2].int_val(), 2);
    EXPECT_EQ(list->elements[3].int_val(), 1);
}

// ============================================================================
// String Operations
// ============================================================================

TEST(EvaluatorString, Append) {
    EXPECT_EQ(pml::test::eval_string("(string-append \"hello\" \" \" \"world\")"),
              "hello world");
}

TEST(EvaluatorString, Length) {
    EXPECT_EQ(pml::test::eval_int("(string-length \"hello\")"), 5);
}

TEST(EvaluatorString, Utf8Length) {
    // "你好" is 2 CJK characters (each 3 bytes in UTF-8)
    EXPECT_EQ(pml::test::eval_int("(string-length \"\xe4\xbd\xa0\xe5\xa5\xbd\")"), 2);
}

TEST(EvaluatorString, Utf8Substring) {
    // "你好世界" = 4 chars. (substring 0 2) → "你好"
    EXPECT_EQ(
        pml::test::eval_string(
            "(substring \"\xe4\xbd\xa0\xe5\xa5\xbd\xe4\xb8\x96\xe7\x95\x8c\" 0 2)"),
        "\xe4\xbd\xa0\xe5\xa5\xbd");
}

TEST(EvaluatorString, Utf8StringRef) {
    // "你好", ref at index 1 → "好"
    EXPECT_EQ(
        pml::test::eval_string("(string-ref \"\xe4\xbd\xa0\xe5\xa5\xbd\" 1)"),
        "\xe5\xa5\xbd");
}

TEST(EvaluatorString, Utf8MakeString) {
    // (make-string 3 "好") → "好好好"
    EXPECT_EQ(
        pml::test::eval_string("(make-string 3 \"\xe5\xa5\xbd\")"),
        "\xe5\xa5\xbd\xe5\xa5\xbd\xe5\xa5\xbd");
}

TEST(EvaluatorString, Utf8StringToList) {
    // "你好" → list of 2 single-character strings
    // Verify by checking string-length of first element is 1
    EXPECT_EQ(
        pml::test::eval_int("(string-length (car (string->list \"\xe4\xbd\xa0\xe5\xa5\xbd\")))"),
        1);
    EXPECT_EQ(
        pml::test::eval_int("(string-length (cadr (string->list \"\xe4\xbd\xa0\xe5\xa5\xbd\")))"),
        1);
}

TEST(EvaluatorString, Utf8Trim) {
    // Trim Unicode whitespace (ideographic space \xE3\x80\x80 = U+3000)
    EXPECT_EQ(
        pml::test::eval_string("(string-trim \"\xe3\x80\x80\xe4\xbd\xa0\xe5\xa5\xbd\xe3\x80\x80\")"),
        "\xe4\xbd\xa0\xe5\xa5\xbd");
}

TEST(EvaluatorString, TrimStillHandlesAscii) {
    // Regular ASCII trim still works
    EXPECT_EQ(pml::test::eval_string("(string-trim \"  hello  \")"), "hello");
}

// ============================================================================
// Type Predicates
// ============================================================================

TEST(EvaluatorPredicates, NumberPredicate) {
    EXPECT_TRUE(pml::test::eval_bool("(number? 42)"));
}

TEST(EvaluatorPredicates, StringPredicate) {
    EXPECT_TRUE(pml::test::eval_bool("(string? \"hi\")"));
}

TEST(EvaluatorPredicates, SymbolPredicate) {
    EXPECT_TRUE(pml::test::eval_bool("(symbol? 'x)"));
}

// ============================================================================
// Do Loop
// ============================================================================

TEST(EvaluatorDo, BasicLoop) {
    EXPECT_EQ(pml::test::eval_int("(do ((i 0 (+ i 1))) ((= i 5) i))"), 5);
}

// ============================================================================
// Quasiquote
// ============================================================================

TEST(EvaluatorQuasiquote, QuotedList) {
    // Test quote (') which produces a list of literal values
    auto result = pml::test::eval("'(1 2 3)");
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->is_list());
    auto list = *result->as_list();
    ASSERT_EQ(list->elements.size(), 3);
    EXPECT_EQ(list->elements[0].int_val(), 1);
    EXPECT_EQ(list->elements[1].int_val(), 2);
    EXPECT_EQ(list->elements[2].int_val(), 3);
}

// ============================================================================
// Error Handling
// ============================================================================

TEST(EvaluatorErrors, ArityError) {
    // Calling a 2-arg lambda with only 1 arg should produce an error
    auto result = pml::test::eval(
        "(define f (lambda (x y) (+ x y))) (f 1)");
    EXPECT_FALSE(result.has_value());
}

// ============================================================================
// Bytecode compilation & VM
// ============================================================================

TEST(BytecodeCompilation, CachesChunkOnListNode) {
  pml::Expr form = pml::make_list({
      pml::Expr(pml::Symbol::interned("+")),
      pml::Expr(int64_t{1}),
      pml::Expr(int64_t{2}),
  });
  auto* sp = std::get_if<std::shared_ptr<pml::ListExpr>>(&form);
  ASSERT_NE(sp, nullptr);
  const pml::BytecodeChunk* c1 = pml::get_compiled_chunk(*sp);
  ASSERT_NE(c1, nullptr);
  const pml::BytecodeChunk* c2 = pml::get_compiled_chunk(*sp);
  EXPECT_EQ(c1, c2);
}

TEST(BytecodeCompilation, ArenaOwnedNodesAreCachedAgainstArenaEpoch) {
  pml::Arena arena;
  {
    pml::ArenaScope scope(&arena);
    pml::Expr form = pml::make_list({
        pml::Expr(pml::Symbol::interned("if")),
        pml::Expr(true),
        pml::Expr(int64_t{1}),
        pml::Expr(int64_t{2}),
    });
    auto* sp = std::get_if<std::shared_ptr<pml::ListExpr>>(&form);
    ASSERT_NE(sp, nullptr);
    ASSERT_TRUE((*sp)->arena_owned);
    const pml::BytecodeChunk* chunk = pml::get_compiled_chunk(*sp);
    ASSERT_NE(chunk, nullptr);
    EXPECT_NE((*sp)->compiled_chunk, nullptr);
    EXPECT_EQ((*sp)->compiled_arena, static_cast<const void*>(&arena));
    EXPECT_EQ((*sp)->compiled_epoch, arena.epoch());
    EXPECT_EQ(pml::get_compiled_chunk(*sp), chunk);
  }
}

TEST(BytecodeExecution, SurvivesArenaReuseAcrossPrograms) {
  pml::Arena arena;
  for (int iter = 0; iter < 3; ++iter) {
    pml::ArenaScope scope(&arena);
    auto exprs = pml::test::parse(
        "(define (sum n acc)"
        "  (if (= n 0) acc (sum (- n 1) (+ acc n))))"
        "(sum 1000 0)");
    ASSERT_TRUE(exprs.has_value());
    auto env = pml::test::make_env();
    pml::Value last = pml::make_nil_value();
    for (const auto& expr : *exprs) {
      auto r = pml::eval_to_value(expr, env);
      ASSERT_TRUE(r.has_value()) << r.error().message;
      last = *r;
    }
    ASSERT_TRUE(last.is_int());
    EXPECT_EQ(last.int_val(), 500500);
  }
}

TEST(BytecodeSemantics, LetParEvaluatesBindingsInOuterScope) {
  EXPECT_EQ(pml::test::eval_int(
      "(define x 1)"
      "(let-par ((x 2) (y x)) (+ (* x 10) y))"), 21);
}

TEST(BytecodeSemantics, LetSequentialAndStaticLocalSlots) {
  EXPECT_EQ(pml::test::eval_int(
      "(define x 100)"
      "(define (f x x y) (+ x y))"
      "(f 1 2 3)"), 5);
  EXPECT_EQ(pml::test::eval_int(
      "(define (g a) (let* ((b (+ a 1)) (c (* b 2))) (+ c b)))"
      "(g 3)"), 12);
}

TEST(BytecodeSemantics, ClosuresCaptureLetBindings) {
  EXPECT_EQ(pml::test::eval_int(
      "(define (make-adder n) (let ((a n)) (lambda (x) (+ a x))))"
      "((make-adder 5) 3)"), 8);
}

TEST(BytecodeSemantics, OrFalsyNormalizedThroughTailCall) {
  auto r = pml::test::eval("(define (zero) 0) (or #f (zero))");
  ASSERT_TRUE(r.has_value());
  ASSERT_TRUE(r->is_bool());
  EXPECT_FALSE(r->bool_val());

  auto r2 = pml::test::eval("(define (zero) 0) (list (or #f (zero)))");
  ASSERT_TRUE(r2.has_value());
  ASSERT_TRUE(r2->is_list());
  auto lst = *r2->as_list();
  ASSERT_EQ(lst->elements.size(), 1u);
  EXPECT_TRUE(lst->elements[0].is_bool());
  EXPECT_FALSE(lst->elements[0].bool_val());
}

TEST(BytecodeSemantics, TailCallsAtDepth100000) {
  EXPECT_EQ(pml::test::eval_int(
      "(define (countdown n acc)"
      "  (if (= n 0) acc (countdown (- n 1) (+ acc 1))))"
      "(countdown 100000 0)"), 100000);
}

TEST(BytecodeSemantics, MacrosAndKeywordsAtRuntime) {
  EXPECT_EQ(pml::test::eval_int(
      "(defmacro twice (x) `(+ ,x ,x))"
      "(define (inc a &key (by 1)) (+ a by))"
      "(for (i 0 5) (twice i))"
      "(inc 10 :by 5)"), 15);
  EXPECT_EQ(pml::test::eval_int(
      "(defmacro twice2 (x) `(+ ,x ,x))"
      "(define (sum-loop n acc)"
      "  (if (= n 0) acc (sum-loop (- n 1) (+ acc (twice2 n)))))"
      "(sum-loop 100 0)"), 10100);
}

TEST(BytecodeSemantics, DynamicSpecialFormRegistrationInvalidatesChunk) {
  auto env = pml::test::make_env();
  pml::Expr form = pml::make_list({
      pml::Expr(pml::Symbol::interned("dyn-bc-form")),
      pml::Expr(int64_t{1}),
  });
  auto before = pml::evaluate(form, env);
  EXPECT_FALSE(before.has_value());

  pml::register_special_form(
      "dyn-bc-form",
      [](const pml::ArenaExprVector&, std::shared_ptr<pml::Environment>,
         pml::SourceLocation) -> pml::Result<pml::EvalResult> {
        return pml::Value(int64_t{77});
      });

  auto after = pml::eval_to_value(form, env);
  ASSERT_TRUE(after.has_value());
  EXPECT_EQ(after->int_val(), 77);
}

TEST(CallStackErrors, TreeAndBytecodeUserCallChains) {
  auto env = pml::test::make_env();
  auto exprs = pml::test::parse(
      "(define (c x) (+ x \"oops\"))"
      "(define (b x) (+ 1 (c x)))"
      "(define (a x) (+ 1 (b x)))"
      "(a 1)");
  ASSERT_TRUE(exprs.has_value()) << exprs.error().message;
  std::vector<pml::Expr> forms = *exprs;
  ASSERT_GE(forms.size(), 4u);

  for (size_t i = 0; i + 1 < forms.size(); ++i) {
    auto r = pml::eval_to_value(forms[i], env);
    ASSERT_TRUE(r.has_value()) << r.error().message;
  }

  auto check_chain = [](const pml::PMLException& err) {
    ASSERT_EQ(err.call_stack.size(), 4u);
    EXPECT_EQ(err.call_stack[0].function_name, "a");
    EXPECT_EQ(err.call_stack[1].function_name, "b");
    EXPECT_EQ(err.call_stack[2].function_name, "c");
    EXPECT_EQ(err.call_stack[3].function_name, "+");
  };

  // First evaluation of the top-level form takes the tree path.
  auto r1 = pml::eval_to_value(forms.back(), env);
  ASSERT_FALSE(r1.has_value());
  check_chain(r1.error());

  // Second evaluation uses the cached bytecode chunk (VM path).
  auto r2 = pml::eval_to_value(forms.back(), env);
  ASSERT_FALSE(r2.has_value());
  check_chain(r2.error());
}
