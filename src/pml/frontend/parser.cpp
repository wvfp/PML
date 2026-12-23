// ==========================================================================================================================================================================================================================================═
// PML Parser — Recursive Descent S-expression Parser
// ==========================================================================================================================================================================================================================================═
//
// Matches the Python PML parser (pml/parser.py) semantics exactly.
// ==========================================================================================================================================================================================================================================═

#include "parser.h"

#include <charconv>
#include <format>
#include <functional>
#include <stdexcept>
#include <utility>

namespace pml {

namespace {

SourceLocation make_range(int line, int column, const std::string& filename,
                          int end_line, int end_column) {
    SourceLocation loc;
    loc.line = line;
    loc.column = column;
    loc.filename = filename;
    loc.end_line = end_line > 0 ? end_line : line;
    loc.end_column = end_column > 0 ? end_column : column;
    return loc;
}

SourceLocation token_range(const Token& token, const std::string& filename) {
    return make_range(token.line, token.column, filename,
                      token.end_line, token.end_column);
}

}  // namespace

// ==========================================================================================================================================================================================================================================═
// Constructor
// ==========================================================================================================================================================================================================================================═

Parser::Parser(std::vector<Token> tokens_, std::string filename_)
    : tokens(std::move(tokens_))
    , filename(std::move(filename_)) {}

// ==========================================================================================================================================================================================================================================═
// Public API
// ==========================================================================================================================================================================================================================================═

auto Parser::parse() -> Result<std::vector<Expr>> {
    auto result = parse_all();
    if (!result.success()) {
        return std::unexpected(result.errors[0]);
    }
    return result.expressions;
}

auto Parser::parse_all() -> ParseResult {
    ParseResult result;
    errors_.clear();

    while (!at_end()) {
        auto expr = parse_expr();
        if (!expr) {
            result.errors.push_back(expr.error());
            synchronize_top_level();
        } else {
            result.expressions.push_back(std::move(*expr));
        }
    }

    // Append any errors recorded by nested recovery (e.g. inside lists).
    if (!errors_.empty()) {
        result.errors.insert(
            result.errors.end(),
            std::make_move_iterator(errors_.begin()),
            std::make_move_iterator(errors_.end()));
        errors_.clear();
    }

    return result;
}

// ==========================================================================================================================================================================================================================================═
// Expression parsing
// ==========================================================================================================================================================================================================================================═

auto Parser::parse_expr() -> Result<Expr> {
    const Token& token = current();

    switch (token.type) {
        // List: ( ... )
        case TokenType::LPAREN:
            return parse_list();

        // Quote sugar: 'expr → (quote expr)
        case TokenType::QUOTE: {
            const Token& token = current();
            SourceLocation loc = token_range(token, filename);
            (void)advance();
            auto expr = parse_expr();
            if (!expr) {
                return std::unexpected(std::move(expr).error());
            }
            loc.end_line = last_location_.end_line;
            loc.end_column = last_location_.end_column;
            last_location_ = loc;
            return make_list({Symbol::interned("quote"), std::move(*expr)}, loc);
        }

        // Quasiquote sugar: `expr → (quasiquote expr)
        case TokenType::QUASIQUOTE: {
            const Token& token = current();
            SourceLocation loc = token_range(token, filename);
            (void)advance();
            auto expr = parse_expr();
            if (!expr) {
                return std::unexpected(std::move(expr).error());
            }
            loc.end_line = last_location_.end_line;
            loc.end_column = last_location_.end_column;
            last_location_ = loc;
            return make_list({Symbol::interned("quasiquote"), std::move(*expr)}, loc);
        }

        // Unquote-splicing: ,@expr → (unquote-splicing expr)
        case TokenType::UNQUOTE_SPLICE: {
            const Token& token = current();
            SourceLocation loc = token_range(token, filename);
            (void)advance();
            auto expr = parse_expr();
            if (!expr) {
                return std::unexpected(std::move(expr).error());
            }
            loc.end_line = last_location_.end_line;
            loc.end_column = last_location_.end_column;
            last_location_ = loc;
            return make_list({Symbol::interned("unquote-splicing"), std::move(*expr)}, loc);
        }

        // Unquote: ,expr → (unquote expr)
        case TokenType::UNQUOTE: {
            const Token& token = current();
            SourceLocation loc = token_range(token, filename);
            (void)advance();
            auto expr = parse_expr();
            if (!expr) {
                return std::unexpected(std::move(expr).error());
            }
            loc.end_line = last_location_.end_line;
            loc.end_column = last_location_.end_column;
            last_location_ = loc;
            return make_list({Symbol::interned("unquote"), std::move(*expr)}, loc);
        }

        // #( — anonymous function (lambda shorthand)
        case TokenType::FNLIT:
            return parse_fnlit();

        // Atom (number, string, boolean, symbol, keyword)
        default:
            return parse_atom();
    }
}

auto Parser::parse_list() -> Result<Expr> {
    // Save the opening ( position for error reporting
    const Token& open_token = current();
    SourceLocation list_loc = token_range(open_token, filename);
    (void)advance();  // skip (

    std::vector<Expr> items;
    std::vector<SourceLocation> item_locs;

    while (!at_end() && current().type != TokenType::RPAREN) {
        const Token& elem_token = current();
        SourceLocation elem_loc = token_range(elem_token, filename);
        auto expr = parse_expr();
        if (!expr) {
            // Panic-mode recovery: record the error and skip to the matching
            // ')' so that parsing can continue with the next expression.
            errors_.push_back(expr.error());
            skip_to_closing_rparen();
            if (!at_end() && current().type == TokenType::RPAREN) {
                const Token& close_tok = current();
                list_loc.end_line = close_tok.end_line > 0 ? close_tok.end_line : close_tok.line;
                list_loc.end_column = close_tok.end_column > 0 ? close_tok.end_column : close_tok.column;
                (void)advance();  // consume )
            }
            last_location_ = list_loc;
            return make_list(std::move(items), list_loc, std::move(item_locs));
        }
        items.push_back(std::move(*expr));
        item_locs.push_back(last_location_.line > 0 ? last_location_ : elem_loc);
    }

    // Unmatched '(' — missing closing ')'
    if (at_end()) {
        // Provide context: show the last successfully parsed expression location
        std::string hint;
        if (!items.empty()) {
            const auto& last_loc = item_locs.back();
            hint = std::format(" (last complete sub-expression at line {})", last_loc.line);
        }
        return std::unexpected(syntax_error(
            list_loc,
            std::format("Unmatched '(' at line {} -- expected closing ')'", list_loc.line) + hint
        ));
    }

    const Token& close_tok = current();
    list_loc.end_line = close_tok.end_line > 0 ? close_tok.end_line : close_tok.line;
    list_loc.end_column = close_tok.end_column > 0 ? close_tok.end_column : close_tok.column;
    (void)advance();  // skip )
    last_location_ = list_loc;
    return make_list(std::move(items), list_loc, std::move(item_locs));
}

auto Parser::parse_atom() -> Result<Expr> {
    const Token& token = current();
    (void)advance();

    const SourceLocation loc = token_range(token, filename);
    last_location_ = loc;

    switch (token.type) {
        case TokenType::INTEGER: {
            try {
                size_t consumed = 0;
                const long long value = std::stoll(token.value, &consumed);
                if (consumed != token.value.size()) {
                    return std::unexpected(syntax_error(
                        loc,
                        std::format("Invalid integer literal: {}", token.value)
                    ));
                }
                return Expr{static_cast<int64_t>(value)};
            } catch (const std::out_of_range&) {
                return std::unexpected(syntax_error(
                    loc,
                    std::format("Integer literal out of range for 64-bit integer: {}", token.value)
                ));
            } catch (const std::invalid_argument&) {
                return std::unexpected(syntax_error(
                    loc,
                    std::format("Invalid integer literal: {}", token.value)
                ));
            }
        }

        case TokenType::FLOAT: {
            try {
                size_t consumed = 0;
                const double value = std::stod(token.value, &consumed);
                if (consumed != token.value.size()) {
                    return std::unexpected(syntax_error(
                        loc,
                        std::format("Invalid float literal: {}", token.value)
                    ));
                }
                return Expr{value};
            } catch (const std::out_of_range&) {
                return std::unexpected(syntax_error(
                    loc,
                    std::format("Float literal out of range: {}", token.value)
                ));
            } catch (const std::invalid_argument&) {
                return std::unexpected(syntax_error(
                    loc,
                    std::format("Invalid float literal: {}", token.value)
                ));
            }
        }

        case TokenType::STRING:
            return Expr{token.value};

        case TokenType::BOOLEAN:
            return Expr{token.value == "#t"};

        case TokenType::KEYWORD:
            return Expr{Keyword{token.value}};

        case TokenType::SYMBOL:
            return Expr{Symbol::interned(token.value)};

        default:
            return std::unexpected(syntax_error(
                loc,
                std::format("Unexpected token: {}", token.value)
            ));
    }
}

auto Parser::parse_fnlit() -> Result<Expr> {
    const Token& token = current();  // the #( token
    SourceLocation loc = token_range(token, filename);
    (void)advance();  // consume FNLIT (#)

    // Expect LPAREN — the body list
    if (at_end() || current().type != TokenType::LPAREN) {
        return std::unexpected(syntax_error(loc, "Expected '(' after # in #()"));
    }

    // Parse the body list: (expr ...)
    // parse_list() returns a ListExpr with all body expressions as elements
    auto list_result = parse_list();
    if (!list_result) return std::unexpected(std::move(list_result).error());
    // Span of the anonymous function literal covers the closing ')' as well.
    loc.end_line = last_location_.end_line;
    loc.end_column = last_location_.end_column;

    auto* lst = get_list(*list_result);
    if (!lst) {
        return std::unexpected(syntax_error(loc, "Internal error: fnlit body is not a list"));
    }

    // Empty body check
    if (lst->empty()) {
        return std::unexpected(syntax_error(loc, "#() requires at least one body expression"));
    }

    // Determine body expression(s):
    // - One element → unwrap to just that expression (e.g., #(42) → body is 42)
    // - Multiple elements → use the entire list as a single body expression (e.g., #(* % 2) → body is (* %2))
    std::vector<Expr> body;
    if (lst->size() == 1) {
        body.push_back(std::move((*lst)[0]));
    } else {
        body.push_back(std::move(*list_result));
    }

    // Detect % / %n placeholders in body
    int max_arg = 0;
    bool bad_placeholder = false;

    // Recursive walker: find %/%n symbols and replace bare % with %1
    std::function<void(Expr&)> process = [&](Expr& e) {
        if (auto* sym = std::get_if<Symbol>(&e)) {
            if (sym->name == "%") {
                sym->name = "%1";
                max_arg = std::max(max_arg, 1);
            } else if (sym->name.size() >= 2 && sym->name[0] == '%') {
                // Check if the rest is all digits (e.g., %1, %2, ... %9)
                bool all_digits = true;
                for (char c : sym->name.substr(1)) {
                    if (c < '0' || c > '9') { all_digits = false; break; }
                }
                if (all_digits) {
                    const std::string digits = sym->name.substr(1);
                    int n = 0;
                    const auto [ptr, ec] =
                        std::from_chars(digits.data(), digits.data() + digits.size(), n);
                    if (ec != std::errc{} || ptr != digits.data() + digits.size() || n <= 0
                        || n > 256) {
                        bad_placeholder = true;
                    } else {
                        max_arg = std::max(max_arg, n);
                    }
                }
            }
        } else if (auto* inner_lst = get_list(e)) {
            // Don't recurse into quote forms — symbols inside quote are literal
            if (!inner_lst->empty() && is_symbol((*inner_lst)[0]) &&
                std::get<Symbol>((*inner_lst)[0]).name == "quote") {
                return;
            }
            for (auto& child : *inner_lst) {
                process(child);
            }
        }
    };

    // Walk body and discover/replace % args
    for (auto& e : body) {
        process(e);
    }

    if (bad_placeholder) {
        return std::unexpected(syntax_error(
            loc, "#() placeholder index must be between 1 and 256"
        ));
    }

    // Build params list: (%1 %2 ... %max_n)
    std::vector<Expr> params;
    for (int i = 1; i <= max_arg; ++i) {
        params.push_back(Expr(Symbol::interned(std::format("%{}", i))));
    }

    // Build (lambda (%1 ... %n) body...)
    std::vector<Expr> lambda_children;
    lambda_children.push_back(Expr(Symbol::interned("lambda")));
    lambda_children.push_back(make_list(std::move(params), loc));
    for (auto& e : body) {
        lambda_children.push_back(std::move(e));
    }

    last_location_ = loc;
    return make_list(std::move(lambda_children), loc);
}

// ==========================================================================================================================================================================================================================================═
// Cursor helpers
// ==========================================================================================================================================================================================================================================═

auto Parser::current() const -> const Token& {
    return tokens[pos];
}

auto Parser::advance() -> const Token& {
    return tokens[pos++];
}

auto Parser::at_end() const -> bool {
    return current().type == TokenType::END_OF_FILE;
}

// ==========================================================================================================================================================================================================================================═
// Panic-mode error recovery
// ==========================================================================================================================================================================================================================================═

bool Parser::is_expr_start(TokenType type) {
    switch (type) {
        case TokenType::LPAREN:
        case TokenType::QUOTE:
        case TokenType::QUASIQUOTE:
        case TokenType::UNQUOTE:
        case TokenType::UNQUOTE_SPLICE:
        case TokenType::FNLIT:
        case TokenType::INTEGER:
        case TokenType::FLOAT:
        case TokenType::STRING:
        case TokenType::BOOLEAN:
        case TokenType::KEYWORD:
        case TokenType::SYMBOL:
            return true;
        default:
            return false;
    }
}

void Parser::synchronize_top_level() {
    while (!at_end()) {
        if (is_expr_start(current().type)) {
            return;
        }
        if (current().type == TokenType::RPAREN) {
            (void)advance();  // skip stray )
            return;
        }
        (void)advance();
    }
}

void Parser::skip_to_closing_rparen() {
    int depth = 0;
    while (!at_end()) {
        const Token& tok = current();
        if (tok.type == TokenType::LPAREN) {
            ++depth;
        } else if (tok.type == TokenType::RPAREN) {
            if (depth == 0) {
                return;
            }
            --depth;
        }
        (void)advance();
    }
}

}  // namespace pml
