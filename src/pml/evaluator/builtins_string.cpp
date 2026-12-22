// ==========================================================================================================================================================================================================================================═
// PML Built-in Procedures — String Operations
// ==========================================================================================================================================================================================================================================═

#include "builtins.h"
#include "builtins_helpers.h"

#include "pml/core/utf8.h"

#include <cctype>
#include <format>
#include <string>

namespace pml {

void register_string_builtins(std::shared_ptr<Environment> env) {
    auto def = [&](const std::string& name, BuiltinProcedure::BuiltinFn fn) {
        auto proc = std::make_shared<BuiltinProcedure>(name, std::move(fn));
        env->define(name, Value(proc));
    };

    def("string-append",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            std::string result;
            for (const auto& arg : args) {
                const auto* s = arg.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("string-append: expected string arguments"));
                }
                result += *s;
            }
            return Value(std::move(result));
        });

    def("string-length",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("string-length: expected string"));
            }
            return Value(static_cast<int64_t>(utf8::codepoint_count(*s)));
        });

    def("substring",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 3) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 3, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("substring: expected string"));
            }
            int64_t start_cp = to_int64(args[1]);  // codepoint index
            int64_t end_cp = to_int64(args[2]);    // codepoint index (exclusive)

            size_t total_cps = utf8::codepoint_count(*s);
            if (start_cp < 0) start_cp = 0;
            if (end_cp > static_cast<int64_t>(total_cps)) end_cp = static_cast<int64_t>(total_cps);
            if (start_cp >= end_cp) return Value(std::string(""));

            size_t byte_start = utf8::byte_offset(*s, static_cast<size_t>(start_cp));
            size_t byte_end   = utf8::byte_offset(*s, static_cast<size_t>(end_cp));
            return Value(s->substr(byte_start, byte_end - byte_start));
        });

    // ---- string-copy, make-string ------------------------------------------------------------

    def("string-copy", [](const std::vector<Value>& args, Environment&) -> Result<Value> {
        if (args.size() != 1) {
            return std::unexpected(
                arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
        }
        const auto* s = args[0].as_string();
        if (!s) {
            return std::unexpected(
                type_error("string-copy: expected string"));
        }
        return Value(*s);
    });

    def("make-string", [](const std::vector<Value>& args, Environment&) -> Result<Value> {
        if (args.size() < 1 || args.size() > 2) {
            return std::unexpected(
                arity_error(SourceLocation{}, 1, static_cast<int>(args.size())));
        }
        if (!is_integer(args[0]) || to_int64(args[0]) < 0) {
            return std::unexpected(
                type_error("make-string: expected non-negative integer"));
        }
        int64_t len = to_int64(args[0]);
        std::string fill = " ";
        if (args.size() == 2) {
            const auto* s = args[1].as_string();
            if (!s || utf8::codepoint_count(*s) != 1) {
                return std::unexpected(
                    type_error("make-string: fill must be a single character string"));
            }
            fill = *s;
        }
        std::string result;
        result.reserve(static_cast<size_t>(len) * fill.size());
        for (int64_t i = 0; i < len; ++i) {
            result += fill;
        }
        return Value(std::move(result));
    });

    def("string-ref",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 2) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 2, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("string-ref: expected string"));
            }
            int64_t index = to_int64(args[1]);
            size_t cp_count = utf8::codepoint_count(*s);
            if (index < 0 || static_cast<size_t>(index) >= cp_count) {
                return std::unexpected(
                    general_error(std::format("string-ref: index {} out of range "
                                               "for string of length {}",
                                               index, cp_count)));
            }
            size_t byte_idx = utf8::byte_offset(*s, static_cast<size_t>(index));
            size_t pos = byte_idx;
            uint32_t cp = utf8::decode_next(*s, pos);
            std::string ch;
            utf8::encode(cp, ch);
            return Value(std::move(ch));
        });

    def("number->string",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            if (!is_number(args[0])) {
                return std::unexpected(
                    type_error("number->string: expected numeric argument"));
            }
            if (args[0].is_double()) {
                return Value(value_to_string(args[0]));
            }
            return Value(std::to_string(to_int64(args[0])));
        });

    def("string->number",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("string->number: expected string"));
            }
            try {
                size_t idx = 0;
                if (s->find('.') != std::string::npos ||
                    s->find('e') != std::string::npos ||
                    s->find('E') != std::string::npos) {
                    double val = std::stod(*s, &idx);
                    if (idx != s->size()) {
                        return std::unexpected(type_error(
                            std::format("string->number: cannot convert '{}'",
                                        *s)));
                    }
                    return Value(val);
                }
                int64_t val = std::stoll(*s, &idx);
                if (idx != s->size()) {
                    return std::unexpected(type_error(
                        std::format("string->number: cannot convert '{}'",
                                    *s)));
                }
                return Value(val);
            } catch (const std::exception&) {
                return std::unexpected(
                    type_error(std::format("string->number: cannot convert '{}'",
                                            *s)));
            }
        });

    def("format",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.empty()) {
                return std::unexpected(
                    type_error("format: expected at least 1 argument"));
            }
            const auto* fmt = args[0].as_string();
            if (!fmt) {
                return std::unexpected(
                    type_error("format: first argument must be string"));
            }
            std::string result = *fmt;
            for (size_t i = 1; i < args.size(); ++i) {
                size_t pos = result.find("~a");
                if (pos == std::string::npos) break;
                result.replace(pos, 2, value_to_string(args[i]));
            }
            return Value(std::move(result));
        });

    def("string->symbol",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("string->symbol: expected string"));
            }
            return Value(Symbol::interned(*s));
        });

    def("symbol->string",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* sym = args[0].as_symbol();
            if (!sym) {
                return std::unexpected(
                    type_error("symbol->string: expected symbol"));
            }
            return Value(std::string(sym->name));
        });

    def("string->list",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* s = args[0].as_string();
            if (!s) {
                return std::unexpected(
                    type_error("string->list: expected string"));
            }
            std::vector<Value> chars;
            size_t pos = 0;
            while (pos < s->size()) {
                size_t start = pos;
                utf8::decode_next(*s, pos);
                chars.push_back(Value(s->substr(start, pos - start)));
            }
            return make_list_value(std::move(chars));
        });

    def("list->string",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() != 1) {
                return std::unexpected(arity_error(
                    SourceLocation{}, 1, static_cast<int>(args.size())));
            }
            const auto* lst = args[0].as_list();
            if (!lst || !*lst) {
                return std::unexpected(
                    type_error("list->string: expected list of strings"));
            }
            std::string result;
            for (const auto& v : (*lst)->elements) {
                const auto* s = v.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("list->string: list elements must be strings"));
                }
                result += *s;
            }
            return Value(std::move(result));
        });

    def("string=?",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() < 2) {
                return std::unexpected(
                    type_error("string=? requires at least 2 arguments"));
            }
            const auto* first = args[0].as_string();
            if (!first) {
                return std::unexpected(
                    type_error("string=?: expected string arguments"));
            }
            for (size_t i = 1; i < args.size(); ++i) {
                const auto* s = args[i].as_string();
                if (!s || *s != *first) return Value(false);
            }
            return Value(true);
        });

    def("string<?",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() < 2) {
                return std::unexpected(
                    type_error("string<? requires at least 2 arguments"));
            }
            std::vector<const std::string*> strs;
            for (const auto& arg : args) {
                const auto* s = arg.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("string<?: expected string arguments"));
                }
                strs.push_back(s);
            }
            for (size_t i = 1; i < strs.size(); ++i) {
                if (!(*strs[i - 1] < *strs[i])) return Value(false);
            }
            return Value(true);
        });

    def("string>?",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() < 2) {
                return std::unexpected(
                    type_error("string>? requires at least 2 arguments"));
            }
            std::vector<const std::string*> strs;
            for (const auto& arg : args) {
                const auto* s = arg.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("string>?: expected string arguments"));
                }
                strs.push_back(s);
            }
            for (size_t i = 1; i < strs.size(); ++i) {
                if (!(*strs[i - 1] > *strs[i])) return Value(false);
            }
            return Value(true);
        });

    def("string<=?",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() < 2) {
                return std::unexpected(
                    type_error("string<=? requires at least 2 arguments"));
            }
            std::vector<const std::string*> strs;
            for (const auto& arg : args) {
                const auto* s = arg.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("string<=?: expected string arguments"));
                }
                strs.push_back(s);
            }
            for (size_t i = 1; i < strs.size(); ++i) {
                if (!(*strs[i - 1] <= *strs[i])) return Value(false);
            }
            return Value(true);
        });

    def("string>=?",
        [](const std::vector<Value>& args, Environment&) -> Result<Value> {
            if (args.size() < 2) {
                return std::unexpected(
                    type_error("string>=? requires at least 2 arguments"));
            }
            std::vector<const std::string*> strs;
            for (const auto& arg : args) {
                const auto* s = arg.as_string();
                if (!s) {
                    return std::unexpected(
                        type_error("string>=?: expected string arguments"));
                }
                strs.push_back(s);
            }
            for (size_t i = 1; i < strs.size(); ++i) {
                if (!(*strs[i - 1] >= *strs[i])) return Value(false);
            }
            return Value(true);
        });

    // ---- string-upcase, string-downcase, string-trim ------------------------------------------------------------

    auto string_case_impl = [](const std::vector<Value>& a, int (*transform_fn)(int),
                                const char* name) -> Result<Value> {
        if (a.size() != 1) return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(a.size())));
        const auto* s = a[0].as_string();
        if (!s) return std::unexpected(type_error(std::string(name) + ": argument must be a string"));
        std::string r = *s;
        for (auto& c : r) c = static_cast<char>(transform_fn(static_cast<unsigned char>(c)));
        return Value(std::move(r));
    };

    def("string-upcase", [string_case_impl](const std::vector<Value>& a, Environment&) -> Result<Value> {
        return string_case_impl(a, std::toupper, "string-upcase");
    });

    def("string-downcase", [string_case_impl](const std::vector<Value>& a, Environment&) -> Result<Value> {
        return string_case_impl(a, std::tolower, "string-downcase");
    });

    def("string-trim", [](const std::vector<Value>& a, Environment&) -> Result<Value> {
        if (a.size() != 1) return std::unexpected(arity_error(SourceLocation{}, 1, static_cast<int>(a.size())));
        const auto* s = a[0].as_string();
        if (!s) return std::unexpected(type_error("string-trim: argument must be a string"));

        size_t len = s->size();
        if (len == 0) return Value(std::string{});

        // Trim leading Unicode whitespace
        size_t start_byte = len;
        {
            size_t p = 0;
            while (p < len) {
                size_t saved = p;
                uint32_t cp = utf8::decode_next(*s, p);
                if (!utf8::is_whitespace(cp)) { start_byte = saved; break; }
            }
        }
        if (start_byte >= len) return Value(std::string{});

        // Trim trailing Unicode whitespace
        size_t end_byte = len;
        {
            size_t p = 0;
            while (p < len) {
                size_t saved = p;
                uint32_t cp = utf8::decode_next(*s, p);
                if (!utf8::is_whitespace(cp)) end_byte = p;  // p is past the non-ws codepoint
            }
        }

        return Value(s->substr(start_byte, end_byte - start_byte));
    });
}

}  // namespace pml
