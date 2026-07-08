#include <gtest/gtest.h>
#include "test_helpers.h"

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

// ============================================================================
// Let Bindings
// ============================================================================

TEST(EvaluatorLet, ParallelBindings) {
    EXPECT_EQ(pml::test::eval_int("(let ((x 1) (y 2)) (+ x y))"), 3);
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
