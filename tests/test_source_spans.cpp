// ==========================================================================================================================================================================================================================================═
// Source span tests — lexer/parser ranges, macro remapping and scene-node provenance
// ==========================================================================================================================================================================================================================================═

#include <gtest/gtest.h>

#include "pml/api/api.h"
#include "pml/api/context.h"
#include "pml/core/source_manager.h"
#include "pml/core/source_span.h"
#include "pml/core/types.h"
#include "pml/frontend/lexer.h"
#include "pml/frontend/parser.h"
#include "pml/graphics/canvas.h"
#include "pml/graphics/objects.h"

#include <memory>
#include <string>
#include <vector>

namespace pml {
namespace {

std::vector<Expr> parse_ok(const std::string& source, const std::string& filename = "<test>") {
    auto tokens = Lexer(source, filename).tokenize();
    if (!tokens) {
        ADD_FAILURE() << "tokenize() failed: " << tokens.error().message;
        return {};
    }
    auto ast = Parser(std::move(*tokens), filename).parse();
    if (!ast) {
        ADD_FAILURE() << "parse() failed: " << ast.error().message;
        return {};
    }
    return std::move(*ast);
}

const ListExpr& as_list(const Expr& e) {
    const auto& ptr = std::get<std::shared_ptr<ListExpr>>(e);
    EXPECT_NE(ptr, nullptr);
    return *ptr;
}

void expect_span(const SourceSpan& span, const SourceManager& sources,
                 const std::string& file,
                 int start_line, int start_column, int end_line, int end_column) {
    ASSERT_TRUE(span.valid());
    EXPECT_EQ(sources.filename_for(span.file_id), file);
    EXPECT_EQ(span.start_line, start_line);
    EXPECT_EQ(span.start_column, start_column);
    EXPECT_EQ(span.end_line, end_line);
    EXPECT_EQ(span.end_column, end_column);
}

const GraphicObject* single_node(PMLRuntime& rt) {
    auto canvas = rt.context().current_canvas;
    if (!canvas) {
        ADD_FAILURE() << "no current canvas";
        return nullptr;
    }
    if (canvas->objects.size() != 1) {
        ADD_FAILURE() << "expected exactly one canvas node, got " << canvas->objects.size();
        return nullptr;
    }
    return &canvas->objects[0];
}

}  // namespace

TEST(SourceSpans, LexerTracksTokenEndPositions) {
    auto tokens = Lexer("(rect 0)\n\"hi\"", "span.pml").tokenize();
    ASSERT_TRUE(tokens.has_value());
    ASSERT_EQ(tokens->size(), 6u);

    const Token& lparen = (*tokens)[0];
    EXPECT_EQ(lparen.type, TokenType::LPAREN);
    EXPECT_EQ(lparen.line, 1);
    EXPECT_EQ(lparen.column, 1);
    EXPECT_EQ(lparen.end_line, 1);
    EXPECT_EQ(lparen.end_column, 2);

    const Token& rect = (*tokens)[1];
    EXPECT_EQ(rect.type, TokenType::SYMBOL);
    EXPECT_EQ(rect.line, 1);
    EXPECT_EQ(rect.column, 2);
    EXPECT_EQ(rect.end_line, 1);
    EXPECT_EQ(rect.end_column, 6);

    const Token& zero = (*tokens)[2];
    EXPECT_EQ(zero.type, TokenType::INTEGER);
    EXPECT_EQ(zero.column, 7);
    EXPECT_EQ(zero.end_column, 8);

    const Token& rparen = (*tokens)[3];
    EXPECT_EQ(rparen.type, TokenType::RPAREN);
    EXPECT_EQ(rparen.column, 8);
    EXPECT_EQ(rparen.end_column, 9);

    const Token& str = (*tokens)[4];
    EXPECT_EQ(str.type, TokenType::STRING);
    EXPECT_EQ(str.value, "hi");
    EXPECT_EQ(str.line, 2);
    EXPECT_EQ(str.column, 1);
    EXPECT_EQ(str.end_line, 2);
    EXPECT_EQ(str.end_column, 5);

    const Token& eof = (*tokens)[5];
    EXPECT_EQ(eof.type, TokenType::END_OF_FILE);
    EXPECT_EQ(eof.line, 2);
    EXPECT_EQ(eof.end_line, 2);
}

TEST(SourceSpans, ParserListSpanCoversWholeExpression) {
    auto exprs = parse_ok("(rect 10 20\n  30 40)");
    ASSERT_EQ(exprs.size(), 1u);
    const ListExpr& list = as_list(exprs[0]);

    EXPECT_EQ(list.location.line, 1);
    EXPECT_EQ(list.location.column, 1);
    EXPECT_EQ(list.location.end_line, 2);
    EXPECT_EQ(list.location.end_column, 9);

    ASSERT_EQ(list.element_locations.size(), 5u);
    EXPECT_EQ(list.element_locations[0].line, 1);
    EXPECT_EQ(list.element_locations[0].column, 2);
    EXPECT_EQ(list.element_locations[0].end_column, 6);
    EXPECT_EQ(list.element_locations[3].line, 2);
    EXPECT_EQ(list.element_locations[3].column, 3);
    EXPECT_EQ(list.element_locations[4].line, 2);
    EXPECT_EQ(list.element_locations[4].column, 6);
    EXPECT_EQ(list.element_locations[4].end_column, 8);
}

TEST(SourceSpans, ParserNestedAndQuoteSpans) {
    auto exprs = parse_ok("(a (b c) d)");
    ASSERT_EQ(exprs.size(), 1u);
    const ListExpr& outer = as_list(exprs[0]);
    ASSERT_EQ(outer.element_locations.size(), 3u);
    EXPECT_EQ(outer.element_locations[1].column, 4);
    EXPECT_EQ(outer.element_locations[1].end_column, 9);

    const ListExpr& inner = as_list(outer.elements[1]);
    EXPECT_EQ(inner.location.line, 1);
    EXPECT_EQ(inner.location.column, 4);
    EXPECT_EQ(inner.location.end_column, 9);

    auto quoted = parse_ok("'(1 2)");
    ASSERT_EQ(quoted.size(), 1u);
    const ListExpr& qlist = as_list(quoted[0]);
    EXPECT_EQ(qlist.location.line, 1);
    EXPECT_EQ(qlist.location.column, 1);
    EXPECT_EQ(qlist.location.end_line, 1);
    EXPECT_EQ(qlist.location.end_column, 7);
}

TEST(SourceSpans, ParserFnLitSpanCoversHashAndBody) {
    auto exprs = parse_ok("#(+ % 1)");
    ASSERT_EQ(exprs.size(), 1u);
    const ListExpr& list = as_list(exprs[0]);
    EXPECT_EQ(list.location.line, 1);
    EXPECT_EQ(list.location.column, 1);
    EXPECT_EQ(list.location.end_line, 1);
    EXPECT_EQ(list.location.end_column, 9);
}

TEST(SourceSpans, EvalRectGetsCallSpan) {
    PMLRuntime rt;
    const std::string source =
        "(canvas 100 100)\n"
        "(add (rect 10 20 30 40 :fill \"#ff0000\"))";
    auto r = rt.execute(source, "span_test.pml");
    ASSERT_TRUE(r.success);

    const GraphicObject* node = single_node(rt);
    ASSERT_NE(node, nullptr);
    ASSERT_TRUE(rt.context().source_manager != nullptr);
    expect_span(node->source, *rt.context().source_manager, "span_test.pml",
                2, 6, 2, 40);
}

TEST(SourceSpans, GroupAndChildrenKeepOwnSpans) {
    PMLRuntime rt;
    const std::string source =
        "(canvas 100 100)\n"
        "(add (group (circle 10 10 5 :fill \"red\") (rect 0 0 5 5 :fill \"blue\")))";
    auto r = rt.execute(source, "group.pml");
    ASSERT_TRUE(r.success);

    const GraphicObject* group = single_node(rt);
    ASSERT_NE(group, nullptr);
    ASSERT_TRUE(rt.context().source_manager != nullptr);
    const SourceManager& sources = *rt.context().source_manager;

    expect_span(group->source, sources, "group.pml", 2, 6, 2, 70);
    ASSERT_EQ(group->children.size(), 2u);
    expect_span(group->children[0].source, sources, "group.pml", 2, 13, 2, 41);
    expect_span(group->children[1].source, sources, "group.pml", 2, 42, 2, 69);
}

TEST(SourceSpans, MacroGeneratedNodesUseCallSiteAndKeepArgs) {
    PMLRuntime rt;
    const std::string source =
        "(defmacro wrap (e)\n"
        "  `(group ,e))\n"
        "(canvas 200 200)\n"
        "(add (wrap\n"
        "  (rect 10 20 30 40 :fill \"red\")))";
    auto r = rt.execute(source, "macro.pml");
    ASSERT_TRUE(r.success) << (r.error.has_value() ? r.error->dump() : "no error");

    const GraphicObject* group = single_node(rt);
    ASSERT_NE(group, nullptr);
    ASSERT_TRUE(rt.context().source_manager != nullptr);
    const SourceManager& sources = *rt.context().source_manager;

    expect_span(group->source, sources, "macro.pml", 4, 6, 5, 34);
    ASSERT_EQ(group->children.size(), 1u);
    expect_span(group->children[0].source, sources, "macro.pml", 5, 3, 5, 33);
}

TEST(SourceSpans, FunctionBodyNodesPointToDefinition) {
    PMLRuntime rt;
    const std::string source =
        "(define (make-box)\n"
        "  (rect 1 2 3 4 :fill \"red\"))\n"
        "(canvas 100 100)\n"
        "(add (make-box))";
    auto r = rt.execute(source, "func.pml");
    ASSERT_TRUE(r.success) << (r.error.has_value() ? r.error->dump() : "no error");

    const GraphicObject* node = single_node(rt);
    ASSERT_NE(node, nullptr);
    ASSERT_TRUE(rt.context().source_manager != nullptr);
    const SourceManager& sources = *rt.context().source_manager;
    // The rect expression lives in the function body (line 2), not the call (line 4).
    expect_span(node->source, sources, "func.pml", 2, 3, 2, 29);
}

TEST(SourceSpans, WrapperBuiltinsPreserveOriginalShapeSpan) {
    PMLRuntime rt;
    const std::string line2 =
        "(add (fill (rect 10 20 30 40 :fill \"red\") \"blue\"))";
    const std::string source = "(canvas 100 100)\n" + line2;
    auto r = rt.execute(source, "wrap.pml");
    ASSERT_TRUE(r.success) << (r.error.has_value() ? r.error->dump() : "no error");

    const GraphicObject* node = single_node(rt);
    ASSERT_NE(node, nullptr);
    ASSERT_TRUE(rt.context().source_manager != nullptr);
    const SourceManager& sources = *rt.context().source_manager;

    const std::string rect_text = "(rect 10 20 30 40 :fill \"red\")";
    const size_t start_idx = line2.find(rect_text);
    ASSERT_NE(start_idx, std::string::npos);
    expect_span(node->source, sources, "wrap.pml",
                2, static_cast<int>(start_idx) + 1,
                2, static_cast<int>(start_idx + rect_text.size()) + 1);
    ASSERT_TRUE(node->fill.has_value());
    EXPECT_EQ(*node->fill, "blue");
}

}  // namespace pml
