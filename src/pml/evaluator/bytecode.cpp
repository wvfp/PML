// ==========================================================================================================================================================================================================================================═
// PML Bytecode — compiler and stack VM for evaluator list forms
// ==========================================================================================================================================================================================================================================═
//
// Compiles AST list forms into a compact stack instruction stream.  Forms with
// native opcodes:
//   quote (atoms), if, begin, and, or, when, unless, define, lambda,
//   let / let* / let-par, set!
// Calls compile to GetVar + runtime macro check + argument evaluation + Call /
// TailCall.  Any other special form (or malformed form) becomes a single
// FallbackForm opcode that invokes the tree evaluator directly, preserving
// exact semantics (macros, dynamic special forms, error messages).
//
// Compiled chunks are cached on the AST ListExpr node:
//   * heap-owned nodes keep the chunk in `compiled_cache`
//   * arena-owned nodes keep a raw pointer validated against the owning arena
//     epoch, with the chunk retained by the arena
// Cache entries are invalidated when the special-form registry generation
// changes.
// ==========================================================================================================================================================================================================================================═

#include "bytecode.h"
#include "evaluator_internal.h"

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pml {

// ==========================================================================================================================================================================================================================================═
// Chunk / instruction definitions
// ==========================================================================================================================================================================================================================================═

namespace {

enum class Op : uint8_t {
    Const,            // push constants[a]
    GetVar,           // push lookup(symbols[a])
    GetLocal,         // push static lookup depth=a, index=b; fallback lookup symbols[c]
    Jump,             // pc = a
    JumpIfFalse,      // pop value; if !truthy pc = a
    JumpIfTrue,       // pop value; if truthy pc = a
    JumpIfFalsyKeep,  // if TOS falsy pc = a; else pop
    JumpIfTruthyKeep, // if TOS truthy pc = a; else pop
    Define,           // pop value; current env define symbols[a]
    Set,              // pop value; current env set symbols[a]
    EnterScope,       // push current env; current env = child
    EnterScopeWith,   // pop N values; child env = extend(name_lists[a], values)
    ExitScope,        // restore previous env
    MakeClosure,      // push Procedure from templates[a]
    Call,             // call calls[a] (non-tail)
    TailCall,         // tail call calls[a]; b = normalize-or-result flag
    JumpIfMacro,      // if TOS is a macro: pop and pc = a
    FallbackForm,     // tree-evaluate fallback_forms[a], push value
    NormalizeOr,      // if TOS falsy replace with #f
    Pop,              // discard TOS
    Return            // return TOS from current frame
};

struct Instruction {
    Op op;
    uint32_t a = 0;
    uint32_t b = 0;
    uint32_t c = 0;
};

struct CallSiteSpec {
    uint32_t argc = 0;
    // (slot index among raw argument values, symbol index of keyword name)
    std::vector<std::pair<uint32_t, uint32_t>> keywords;
    SourceLocation location;
};

struct ProcedureTemplate {
    std::vector<std::string> params;
    std::optional<ParamInfo> param_info;
    Expr body;
    std::optional<std::string> name;
};

}  // namespace

struct BytecodeChunk {
    std::vector<Instruction> code;
    std::vector<Value> constants;
    std::vector<std::string> symbols;
    std::vector<std::vector<std::string>> name_lists;
    std::vector<CallSiteSpec> calls;
    std::vector<ProcedureTemplate> templates;
    std::vector<const ListExpr*> fallback_forms;
    uint32_t form_generation = 0;
};

namespace {

// ==========================================================================================================================================================================================================================================═
// Compiler
// ==========================================================================================================================================================================================================================================═

std::optional<Value> atom_to_value(const Expr& expr) {
    return std::visit(
        [](const auto& arg) -> std::optional<Value> {
            using T = std::decay_t<decltype(arg)>;
            if constexpr (std::is_same_v<T, std::nullptr_t> ||
                          std::is_same_v<T, int64_t> ||
                          std::is_same_v<T, double> ||
                          std::is_same_v<T, std::string> ||
                          std::is_same_v<T, bool> ||
                          std::is_same_v<T, Symbol> ||
                          std::is_same_v<T, Keyword>) {
                return Value(arg);
            } else {
                return std::nullopt;
            }
        },
        expr);
}

struct CompileScope {
    std::vector<std::string> names;

    void add(const std::string& name) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    }

    [[nodiscard]] std::optional<uint32_t> index_of(const std::string& name) const {
        for (size_t i = 0; i < names.size(); ++i) {
            if (names[i] == name) {
                return static_cast<uint32_t>(i);
            }
        }
        return std::nullopt;
    }
};

class Compiler {
public:
    explicit Compiler(std::vector<CompileScope> initial_scopes = {})
        : scopes_(std::move(initial_scopes)) {}

    BytecodeChunk finish() {
        return std::move(chunk_);
    }

    void compile_root_list(const ListExpr& list, uint32_t generation) {
        chunk_.form_generation = generation;
        compile_list(list, true, false);
        emit(Op::Return);
    }

private:
    BytecodeChunk chunk_;
    // Compile-time lexical scopes; back() is depth 0 (current env).
    std::vector<CompileScope> scopes_;
    std::unordered_map<std::string, uint32_t> symbol_index_;

    uint32_t add_symbol(const std::string& name) {
        auto it = symbol_index_.find(name);
        if (it != symbol_index_.end()) {
            return it->second;
        }
        uint32_t idx = static_cast<uint32_t>(chunk_.symbols.size());
        chunk_.symbols.push_back(name);
        symbol_index_.emplace(name, idx);
        return idx;
    }

    uint32_t add_constant(Value value) {
        uint32_t idx = static_cast<uint32_t>(chunk_.constants.size());
        chunk_.constants.push_back(std::move(value));
        return idx;
    }

    size_t emit(Op op, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) {
        size_t idx = chunk_.code.size();
        chunk_.code.push_back(Instruction{op, a, b, c});
        return idx;
    }

    void patch_jump(size_t instr_index, size_t target) {
        chunk_.code[instr_index].a = static_cast<uint32_t>(target);
    }

    uint32_t emit_fallback(const ListExpr* list) {
        uint32_t idx = static_cast<uint32_t>(chunk_.fallback_forms.size());
        chunk_.fallback_forms.push_back(list);
        emit(Op::FallbackForm, idx);
        return idx;
    }

    [[nodiscard]] std::optional<Environment::VarRef> resolve_local(
        const std::string& name) const {
        for (size_t i = scopes_.size(); i-- > 0;) {
            if (auto idx = scopes_[i].index_of(name)) {
                Environment::VarRef ref;
                ref.depth = scopes_.size() - 1 - i;
                ref.index = *idx;
                return ref;
            }
        }
        return std::nullopt;
    }

    uint32_t add_template(std::vector<std::string> params,
                          std::optional<ParamInfo> param_info,
                          Expr body,
                          std::optional<std::string> name) {
        if (param_info) {
            for (auto& expr : param_info->default_exprs) {
                expr = clone_expr_to_heap(expr);
            }
        }
        uint32_t idx = static_cast<uint32_t>(chunk_.templates.size());
        chunk_.templates.push_back(ProcedureTemplate{
            std::move(params), std::move(param_info), std::move(body), std::move(name)});
        return idx;
    }

    void compile_expr(const Expr& expr, bool tail, bool or_norm = false) {
        if (tail && or_norm) {
            compile_expr_inner(expr, true, true);
            emit(Op::NormalizeOr);
            return;
        }
        compile_expr_inner(expr, tail, false);
    }

    void compile_expr_inner(const Expr& expr, bool tail, bool or_norm) {
        if (const auto* list = std::get_if<std::shared_ptr<ListExpr>>(&expr)) {
            if (*list) {
                compile_list(**list, tail, or_norm);
                return;
            }
            emit(Op::Const, add_constant(Value(nullptr)));
            return;
        }
        if (const auto* sym = std::get_if<Symbol>(&expr)) {
            if (auto ref = resolve_local(sym->name)) {
                emit(Op::GetLocal,
                     static_cast<uint32_t>(ref->depth),
                     static_cast<uint32_t>(ref->index),
                     add_symbol(sym->name));
                return;
            }
            emit(Op::GetVar, add_symbol(sym->name));
            return;
        }
        auto atom = atom_to_value(expr);
        if (!atom) {
            emit(Op::Const, add_constant(Value(nullptr)));
            return;
        }
        emit(Op::Const, add_constant(std::move(*atom)));
    }

    void compile_sequence(const ArenaExprVector& elements, size_t start,
                          bool tail, bool or_norm) {
        for (size_t i = start; i < elements.size(); ++i) {
            bool is_last = (i + 1 == elements.size());
            if (is_last) {
                compile_expr(elements[i], tail, or_norm);
            } else {
                compile_expr(elements[i], false, false);
                emit(Op::Pop);
            }
        }
    }

    void compile_list(const ListExpr& list, bool tail, bool or_norm) {
        const auto& elements = list.elements;
        if (elements.empty()) {
            emit_fallback(&list);
            return;
        }
        if (const auto* head_sym = std::get_if<Symbol>(&elements[0])) {
            const std::string& name = head_sym->name;
            if (is_special_form_name(name)) {
                if (!is_special_form_overridden(name) &&
                    compile_special(list, name, tail, or_norm)) {
                    return;
                }
                emit_fallback(&list);
                return;
            }
            if (compile_call(list, name, tail, or_norm)) {
                return;
            }
        }
        emit_fallback(&list);
    }

    bool compile_special(const ListExpr& list, const std::string& name,
                         bool tail, bool or_norm) {
        const auto& elements = list.elements;

        if (name == "quote") {
            if (elements.size() != 2) return false;
            auto atom = atom_to_value(elements[1]);
            if (!atom) return false;  // quoted list → tree fallback
            emit(Op::Const, add_constant(std::move(*atom)));
            return true;
        }

        if (name == "if") {
            if (elements.size() < 3 || elements.size() > 4) return false;
            compile_expr(elements[1], false, false);
            size_t jf = emit(Op::JumpIfFalse, 0);
            compile_expr(elements[2], tail, or_norm);
            size_t jmp = emit(Op::Jump, 0);
            patch_jump(jf, chunk_.code.size());
            if (elements.size() == 4) {
                compile_expr(elements[3], tail, or_norm);
            } else {
                emit(Op::Const, add_constant(Value(nullptr)));
            }
            patch_jump(jmp, chunk_.code.size());
            return true;
        }

        if (name == "begin") {
            if (elements.size() == 1) {
                emit(Op::Const, add_constant(Value(nullptr)));
                return true;
            }
            compile_sequence(elements, 1, tail, or_norm);
            return true;
        }

        if (name == "and") {
            if (elements.size() == 1) {
                emit(Op::Const, add_constant(Value(true)));
                return true;
            }
            std::vector<size_t> short_jumps;
            for (size_t i = 1; i + 1 < elements.size(); ++i) {
                compile_expr(elements[i], false, false);
                short_jumps.push_back(emit(Op::JumpIfFalsyKeep, 0));
            }
            compile_expr(elements.back(), tail, or_norm);
            size_t end = chunk_.code.size();
            for (size_t j : short_jumps) patch_jump(j, end);
            return true;
        }

        if (name == "or") {
            if (elements.size() == 1) {
                emit(Op::Const, add_constant(Value(false)));
                return true;
            }
            std::vector<size_t> short_jumps;
            for (size_t i = 1; i + 1 < elements.size(); ++i) {
                compile_expr(elements[i], false, false);
                short_jumps.push_back(emit(Op::JumpIfTruthyKeep, 0));
            }
            if (tail) {
                compile_expr(elements.back(), true, true);
            } else {
                compile_expr(elements.back(), false, false);
                emit(Op::NormalizeOr);
            }
            size_t end = chunk_.code.size();
            for (size_t j : short_jumps) patch_jump(j, end);
            return true;
        }

        if (name == "when" || name == "unless") {
            if (elements.size() < 3) return false;
            compile_expr(elements[1], false, false);
            size_t branch = emit(name == "when" ? Op::JumpIfFalse : Op::JumpIfTrue, 0);
            compile_sequence(elements, 2, tail, or_norm);
            size_t jmp = emit(Op::Jump, 0);
            patch_jump(branch, chunk_.code.size());
            emit(Op::Const, add_constant(Value(nullptr)));
            patch_jump(jmp, chunk_.code.size());
            return true;
        }

        if (name == "define") {
            if (elements.size() < 3) return false;
            const Expr& target = elements[1];
            if (const auto* target_list = get_list(target)) {
                if (target_list->empty()) return false;
                auto fn_name = [&]() -> std::optional<std::string> {
                    if (const auto* sym = std::get_if<Symbol>(&(*target_list)[0])) {
                        return sym->name;
                    }
                    return std::nullopt;
                }();
                if (!fn_name) return false;

                std::vector<Expr> param_exprs;
                param_exprs.reserve(target_list->size() - 1);
                for (size_t j = 1; j < target_list->size(); ++j) {
                    param_exprs.push_back((*target_list)[j]);
                }
                auto parsed = parse_lambda_params(param_exprs);
                if (!parsed) return false;

                std::vector<Expr> body_exprs;
                body_exprs.reserve(elements.size() - 2);
                for (size_t j = 2; j < elements.size(); ++j) {
                    body_exprs.push_back(elements[j]);
                }

                std::optional<ParamInfo> pinfo;
                if (parsed->saw_ampersand) {
                    pinfo = std::move(parsed->pinfo);
                }
                uint32_t tpl = add_template(
                    std::move(parsed->params), std::move(pinfo),
                    make_body_from_vector(body_exprs), *fn_name);
                emit(Op::MakeClosure, tpl);
                emit(Op::Define, add_symbol(*fn_name));
                emit(Op::Const, add_constant(Value(nullptr)));
                return true;
            }
            if (!std::holds_alternative<Symbol>(target)) return false;
            const std::string& var_name = std::get<Symbol>(target).name;
            compile_expr(elements[2], false, false);
            emit(Op::Define, add_symbol(var_name));
            emit(Op::Const, add_constant(Value(nullptr)));
            return true;
        }

        if (name == "lambda") {
            if (elements.size() < 3) return false;
            const auto* params_list = get_list(elements[1]);
            if (!params_list) return false;
            std::vector<Expr> param_exprs(params_list->begin(), params_list->end());
            auto parsed = parse_lambda_params(param_exprs);
            if (!parsed) return false;

            std::vector<Expr> body_exprs;
            body_exprs.reserve(elements.size() - 2);
            for (size_t j = 2; j < elements.size(); ++j) {
                body_exprs.push_back(elements[j]);
            }
            std::optional<ParamInfo> pinfo;
            if (parsed->saw_ampersand) {
                pinfo = std::move(parsed->pinfo);
            }
            uint32_t tpl = add_template(
                std::move(parsed->params), std::move(pinfo),
                make_body_from_vector(body_exprs), std::nullopt);
            emit(Op::MakeClosure, tpl);
            return true;
        }

        if (name == "let" || name == "let*") {
            if (elements.size() < 3) return false;
            const auto* bindings = get_list(elements[1]);
            if (!bindings) return false;

            std::vector<std::pair<std::string, const Expr*>> parsed;
            parsed.reserve(bindings->size());
            for (const auto& binding : *bindings) {
                const auto* pair = get_list(binding);
                if (!pair || pair->size() != 2) return false;
                const auto* bname = std::get_if<Symbol>(&(*pair)[0]);
                if (!bname) return false;
                parsed.emplace_back(bname->name, &(*pair)[1]);
            }

            emit(Op::EnterScope);
            scopes_.emplace_back();
            for (const auto& [binding_name, value_expr] : parsed) {
                compile_expr(*value_expr, false, false);
                emit(Op::Define, add_symbol(binding_name));
                scopes_.back().add(binding_name);
            }
            compile_sequence(elements, 2, tail, or_norm);
            if (!tail) {
                emit(Op::ExitScope);
            }
            scopes_.pop_back();
            return true;
        }

        if (name == "let-par") {
            if (elements.size() < 3) return false;
            const auto* bindings = get_list(elements[1]);
            if (!bindings) return false;

            std::vector<std::string> names;
            std::vector<const Expr*> value_exprs;
            names.reserve(bindings->size());
            value_exprs.reserve(bindings->size());
            for (const auto& binding : *bindings) {
                const auto* pair = get_list(binding);
                if (!pair || pair->size() != 2) return false;
                const auto* bname = std::get_if<Symbol>(&(*pair)[0]);
                if (!bname) return false;
                names.push_back(bname->name);
                value_exprs.push_back(&(*pair)[1]);
            }

            for (const Expr* value_expr : value_exprs) {
                compile_expr(*value_expr, false, false);
            }
            uint32_t names_idx = static_cast<uint32_t>(chunk_.name_lists.size());
            chunk_.name_lists.push_back(names);
            emit(Op::EnterScopeWith, names_idx);

            scopes_.emplace_back();
            for (const auto& n : names) scopes_.back().add(n);
            compile_sequence(elements, 2, tail, or_norm);
            if (!tail) {
                emit(Op::ExitScope);
            }
            scopes_.pop_back();
            return true;
        }

        if (name == "set!") {
            if (elements.size() != 3) return false;
            const auto* sym = std::get_if<Symbol>(&elements[1]);
            if (!sym) return false;
            compile_expr(elements[2], false, false);
            emit(Op::Set, add_symbol(sym->name));
            emit(Op::Const, add_constant(Value(nullptr)));
            return true;
        }

        return false;
    }

    bool compile_call(const ListExpr& list, const std::string& head_name,
                      bool tail, bool or_norm) {
        const auto& elements = list.elements;

        std::vector<const Expr*> slots;
        std::vector<std::pair<uint32_t, std::string>> keyword_slots;
        size_t i = 1;
        while (i < elements.size()) {
            if (const auto* kw = std::get_if<Keyword>(&elements[i])) {
                if (i + 1 >= elements.size()) {
                    return false;  // malformed keyword: let the tree path report it
                }
                uint32_t slot = static_cast<uint32_t>(slots.size());
                keyword_slots.emplace_back(slot, kw->name);
                slots.push_back(&elements[i + 1]);
                i += 2;
            } else {
                slots.push_back(&elements[i]);
                i += 1;
            }
        }

        emit(Op::GetVar, add_symbol(head_name));
        size_t macro_jump = emit(Op::JumpIfMacro, 0);

        for (const Expr* slot_expr : slots) {
            compile_expr(*slot_expr, false, false);
        }

        CallSiteSpec spec;
        spec.argc = static_cast<uint32_t>(slots.size());
        spec.location = list.location;
        spec.keywords.reserve(keyword_slots.size());
        for (const auto& [slot, kw_name] : keyword_slots) {
            spec.keywords.emplace_back(slot, add_symbol(kw_name));
        }
        uint32_t call_idx = static_cast<uint32_t>(chunk_.calls.size());
        chunk_.calls.push_back(std::move(spec));

        if (tail) {
            emit(Op::TailCall, call_idx, or_norm ? 1 : 0);
        } else {
            emit(Op::Call, call_idx);
        }
        size_t done_jump = emit(Op::Jump, 0);

        patch_jump(macro_jump, chunk_.code.size());
        emit_fallback(&list);
        patch_jump(done_jump, chunk_.code.size());
        return true;
    }
};

// ==========================================================================================================================================================================================================================================═
// Procedure parameter scope modelling
// ==========================================================================================================================================================================================================================================═

CompileScope param_scope_for(const Procedure& proc) {
    CompileScope scope;
    if (proc.param_info) {
        const auto& info = *proc.param_info;
        const size_t n = info.names.size();
        for (size_t i = 0; i < info.required_count && i < n; ++i) {
            scope.add(info.names[i]);
        }
        const size_t optional_end = std::min(info.required_count + info.optional_count, n);
        for (size_t i = info.required_count; i < optional_end; ++i) {
            scope.add(info.names[i]);
        }
        for (size_t i = optional_end; i < n; ++i) {
            if (info.has_rest && i == info.rest_index) continue;
            scope.add(info.names[i]);
        }
        if (info.has_rest && info.rest_index < n) {
            scope.add(info.names[info.rest_index]);
        }
        return scope;
    }

    auto dot_it = std::find(proc.params.begin(), proc.params.end(), std::string("."));
    if (dot_it != proc.params.end()) {
        for (auto it = proc.params.begin(); it != dot_it; ++it) {
            scope.add(*it);
        }
        auto rest_it = dot_it + 1;
        if (rest_it != proc.params.end()) {
            scope.add(*rest_it);
        }
    } else {
        for (const auto& p : proc.params) {
            scope.add(p);
        }
    }
    return scope;
}

std::shared_ptr<BytecodeChunk> compile_procedure_body(
    const Procedure& proc, const ListExpr& body_list, uint32_t generation) {
    auto compiler = Compiler({param_scope_for(proc)});
    compiler.compile_root_list(body_list, generation);
    return std::make_shared<BytecodeChunk>(compiler.finish());
}

// ==========================================================================================================================================================================================================================================═
// Cache management
// ==========================================================================================================================================================================================================================================═

const BytecodeChunk* cached_chunk_for(
    const std::shared_ptr<ListExpr>& list, Arena* arena, uint32_t generation) {
    if (!list) return nullptr;
    if (list->arena_owned) {
        if (!arena) return nullptr;
        if (list->compiled_chunk &&
            list->compiled_arena == arena &&
            list->compiled_epoch == arena->epoch() &&
            list->compiled_form_generation == generation) {
            return static_cast<const BytecodeChunk*>(list->compiled_chunk);
        }
        return nullptr;
    }
    if (list->compiled_cache &&
        list->compiled_form_generation == generation) {
        return static_cast<const BytecodeChunk*>(list->compiled_cache.get());
    }
    return nullptr;
}

std::shared_ptr<BytecodeChunk> store_chunk_for(
    const std::shared_ptr<ListExpr>& list, Arena* arena, uint32_t generation,
    std::shared_ptr<BytecodeChunk> chunk) {
    if (!list || !chunk) return chunk;
    if (list->arena_owned) {
        if (arena) {
            arena->retain(std::static_pointer_cast<void>(chunk));
            list->compiled_chunk = chunk.get();
            list->compiled_arena = arena;
            list->compiled_epoch = arena->epoch();
            list->compiled_form_generation = generation;
        }
        return chunk;
    }
    list->compiled_cache = std::static_pointer_cast<void>(chunk);
    list->compiled_form_generation = generation;
    return chunk;
}

}  // namespace

// ==========================================================================================================================================================================================================================================═
// Public compilation entry points
// ==========================================================================================================================================================================================================================================═

std::shared_ptr<BytecodeChunk> get_compiled_chunk_owned(
    const std::shared_ptr<ListExpr>& list, bool lazy) {
    if (!list) return nullptr;
    Arena* arena = detail::active_arena();
    const uint32_t generation = special_form_generation();

    if (const auto* cached = cached_chunk_for(list, arena, generation)) {
        if (!list->arena_owned && list->compiled_cache) {
            return std::static_pointer_cast<BytecodeChunk>(list->compiled_cache);
        }
        // Arena-owned node: the arena holds the only owning reference, so hand
        // out an aliasing pointer.  Callers that need a hard guarantee must run
        // with the arena alive, which the evaluator always does.
        return std::shared_ptr<BytecodeChunk>(
            const_cast<BytecodeChunk*>(cached), [](BytecodeChunk*) {});
    }
    if (list->arena_owned && !arena) {
        return nullptr;
    }
    if (lazy && list->compile_seen == 0) {
        list->compile_seen = 1;
        return nullptr;
    }

    auto compiler = Compiler();
    compiler.compile_root_list(*list, generation);
    auto chunk = std::make_shared<BytecodeChunk>(compiler.finish());
    return store_chunk_for(list, arena, generation, std::move(chunk));
}

const BytecodeChunk* get_compiled_chunk(
    const std::shared_ptr<ListExpr>& list, bool lazy) {
    return get_compiled_chunk_owned(list, lazy).get();
}

std::shared_ptr<BytecodeChunk> ensure_procedure_chunk(const Procedure& proc) {
    auto* body_ptr = std::get_if<std::shared_ptr<ListExpr>>(&proc.body);
    if (!body_ptr || !*body_ptr) return nullptr;
    const auto& body_list = *body_ptr;

    Arena* arena = detail::active_arena();
    const uint32_t generation = special_form_generation();

    if (const auto* cached = cached_chunk_for(body_list, arena, generation)) {
        if (!body_list->arena_owned && body_list->compiled_cache) {
            auto owning = std::static_pointer_cast<BytecodeChunk>(
                body_list->compiled_cache);
            proc.compiled_body = std::static_pointer_cast<void>(owning);
            return owning;
        }
        // Arena-owned body (unusual for Procedures): keep a non-owning alias
        // only for the compiled_body field; the arena retains the chunk.
        auto alias = std::shared_ptr<BytecodeChunk>(
            const_cast<BytecodeChunk*>(cached), [](BytecodeChunk*) {});
        proc.compiled_body = std::static_pointer_cast<void>(alias);
        return alias;
    }

    auto chunk = compile_procedure_body(proc, **body_ptr, generation);
    auto stored = store_chunk_for(body_list, arena, generation, chunk);
    proc.compiled_body = std::static_pointer_cast<void>(stored);
    return stored;
}

// ==========================================================================================================================================================================================================================================═
// VM execution
// ==========================================================================================================================================================================================================================================═

namespace {

struct VMFrame {
    std::shared_ptr<BytecodeChunk> owned_chunk;
    const BytecodeChunk* chunk = nullptr;
    std::shared_ptr<Environment> env;
    std::vector<std::shared_ptr<Environment>> env_stack;
    std::vector<Value> stack;
    size_t pc = 0;
    bool or_falsy_to_false = false;
    std::string proc_name;
    SourceLocation call_site;

    void reset() {
        owned_chunk.reset();
        chunk = nullptr;
        env.reset();
        env_stack.clear();
        stack.clear();
        pc = 0;
        or_falsy_to_false = false;
        proc_name.clear();
        call_site = SourceLocation{};
    }
};

/// Reusable frame storage.  Keeping vector capacities across evaluations avoids
/// per-form heap allocations for the common single-frame case; nested VM runs
/// (e.g. a fallback opcode triggering another evaluation) use a local state.
struct VMExecState {
    std::vector<VMFrame> frames;
    size_t depth = 0;

    VMFrame& top() { return frames[depth - 1]; }
    [[nodiscard]] bool empty() const noexcept { return depth == 0; }

    VMFrame& push() {
        if (depth >= frames.size()) {
            frames.emplace_back();
        }
        VMFrame& f = frames[depth++];
        return f;
    }

    void pop() {
        frames[depth - 1].reset();
        --depth;
    }

    void clear_all() {
        for (auto& f : frames) {
            f.reset();
        }
        depth = 0;
    }
};

thread_local VMExecState tls_vm_state;
thread_local bool tls_vm_in_use = false;

}  // namespace

Result<Value> run_bytecode_impl(const BytecodeChunk* chunk,
                               std::shared_ptr<BytecodeChunk> owned,
                               std::shared_ptr<Environment> env) {
    if (!chunk) {
        return std::unexpected(general_error("bytecode: null chunk"));
    }

    VMExecState local_state;
    const bool use_tls = !tls_vm_in_use;
    VMExecState* state = use_tls ? &tls_vm_state : &local_state;
    if (use_tls) {
        tls_vm_in_use = true;
    }
    struct PoolGuard {
        bool used;
        ~PoolGuard() {
            if (used) tls_vm_in_use = false;
        }
    } pool_guard{use_tls};

    state->clear_all();

    {
        VMFrame& root = state->push();
        // Root frame owns its chunk: another thread bumping the special-form
        // generation invalidates the AST cache, which would otherwise drop the
        // last reference to a chunk that is still executing.
        root.owned_chunk = std::move(owned);
        root.chunk = chunk;
        root.env = std::move(env);
    }

    auto deliver_return = [&](Value value, bool extra_normalize)
        -> std::optional<Result<Value>> {
        VMFrame& top = state->top();
        bool normalize = top.or_falsy_to_false || extra_normalize;
        state->pop();
        if (normalize && !is_truthy(value)) {
            value = Value(false);
        }
        if (state->empty()) {
            return Result<Value>(std::move(value));
        }
        state->top().stack.push_back(std::move(value));
        return std::nullopt;
    };

    // Prepend active VM call frames (outermost first) to an error's call stack.
    auto fail = [&](PMLException err) -> Result<Value> {
        size_t extra = 0;
        for (size_t i = 0; i < state->depth; ++i) {
            const auto& f = state->frames[i];
            if (!f.proc_name.empty() || f.call_site.line > 0) {
                ++extra;
            }
        }
        if (extra > 0) {
            std::vector<CallFrame> combined;
            combined.reserve(extra + err.call_stack.size());
            for (size_t i = 0; i < state->depth; ++i) {
                const auto& f = state->frames[i];
                if (!f.proc_name.empty() || f.call_site.line > 0) {
                    combined.push_back(CallFrame{f.proc_name, f.call_site});
                }
            }
            combined.insert(combined.end(),
                            err.call_stack.begin(), err.call_stack.end());
            err.call_stack = std::move(combined);
        }
        return std::unexpected(std::move(err));
    };

    auto prepend_callee_frame = [](PMLException err,
                                   const std::optional<std::string>& name,
                                   const SourceLocation& site) -> PMLException {
        if ((name.has_value() && !name->empty()) || site.line > 0) {
            err.call_stack.insert(err.call_stack.begin(),
                                  CallFrame{name.value_or(""), site});
        }
        return err;
    };

    while (!state->empty()) {
        VMFrame& fr = state->top();
        const BytecodeChunk& code_chunk = *fr.chunk;

        if (fr.pc >= code_chunk.code.size()) {
            Value v = fr.stack.empty() ? Value(nullptr) : std::move(fr.stack.back());
            if (auto finished = deliver_return(std::move(v), false)) {
                return *finished;
            }
            continue;
        }

        const Instruction ins = code_chunk.code[fr.pc++];
        switch (ins.op) {
            case Op::Const:
                fr.stack.push_back(code_chunk.constants[ins.a]);
                break;

            case Op::GetVar: {
                auto v = lookup_symbol(fr.env, code_chunk.symbols[ins.a]);
                if (!v) return fail(std::move(v).error());
                fr.stack.push_back(std::move(*v));
                break;
            }

            case Op::GetLocal: {
                Environment::VarRef ref{ins.a, ins.b};
                Value out;
                if (fr.env->try_get(ref, out)) {
                    fr.stack.push_back(std::move(out));
                } else {
                    auto v = lookup_symbol(fr.env, code_chunk.symbols[ins.c]);
                    if (!v) return fail(std::move(v).error());
                    fr.stack.push_back(std::move(*v));
                }
                break;
            }

            case Op::Jump:
                fr.pc = ins.a;
                break;

            case Op::JumpIfFalse: {
                Value v = std::move(fr.stack.back());
                fr.stack.pop_back();
                if (!is_truthy(v)) fr.pc = ins.a;
                break;
            }

            case Op::JumpIfTrue: {
                Value v = std::move(fr.stack.back());
                fr.stack.pop_back();
                if (is_truthy(v)) fr.pc = ins.a;
                break;
            }

            case Op::JumpIfFalsyKeep:
                if (!is_truthy(fr.stack.back())) {
                    fr.pc = ins.a;
                } else {
                    fr.stack.pop_back();
                }
                break;

            case Op::JumpIfTruthyKeep:
                if (is_truthy(fr.stack.back())) {
                    fr.pc = ins.a;
                } else {
                    fr.stack.pop_back();
                }
                break;

            case Op::Define: {
                Value v = std::move(fr.stack.back());
                fr.stack.pop_back();
                fr.env->define(code_chunk.symbols[ins.a], v);
                break;
            }

            case Op::Set: {
                Value v = std::move(fr.stack.back());
                fr.stack.pop_back();
                auto r = fr.env->set(code_chunk.symbols[ins.a], v);
                if (!r) return fail(std::move(r).error());
                break;
            }

            case Op::EnterScope: {
                fr.env_stack.push_back(fr.env);
                fr.env = std::make_shared<Environment>(fr.env);
                break;
            }

            case Op::EnterScopeWith: {
                const auto& names = code_chunk.name_lists[ins.a];
                const size_t count = names.size();
                if (fr.stack.size() < count) {
                    return fail(general_error("bytecode: stack underflow"));
                }
                std::vector<Value> values;
                values.reserve(count);
                const size_t start = fr.stack.size() - count;
                for (size_t i = start; i < fr.stack.size(); ++i) {
                    values.push_back(std::move(fr.stack[i]));
                }
                fr.stack.resize(start);
                fr.env_stack.push_back(fr.env);
                fr.env = fr.env->extend(names, values);
                break;
            }

            case Op::ExitScope: {
                if (fr.env_stack.empty()) {
                    return fail(general_error("bytecode: scope underflow"));
                }
                fr.env = std::move(fr.env_stack.back());
                fr.env_stack.pop_back();
                break;
            }

            case Op::MakeClosure: {
                const auto& tpl = code_chunk.templates[ins.a];
                auto proc = std::make_shared<Procedure>(
                    tpl.params, tpl.body, fr.env, tpl.name, tpl.param_info);
                fr.stack.push_back(Value(std::move(proc)));
                break;
            }

            case Op::JumpIfMacro: {
                const Value& top = fr.stack.back();
                const auto* mac = top.as_macro();
                if (mac && *mac) {
                    fr.stack.pop_back();
                    fr.pc = ins.a;
                }
                break;
            }

            case Op::FallbackForm: {
                const ListExpr* form = code_chunk.fallback_forms[ins.a];
                auto tree_result = evaluate_list_tree_impl(*form, fr.env);
                if (!tree_result) {
                    return fail(std::move(tree_result).error());
                }
                auto value = trampoline(std::move(tree_result));
                if (!value) return fail(std::move(value).error());
                fr.stack.push_back(std::move(*value));
                break;
            }

            case Op::NormalizeOr:
                if (!is_truthy(fr.stack.back())) {
                    fr.stack.back() = Value(false);
                }
                break;

            case Op::Pop:
                fr.stack.pop_back();
                break;

            case Op::Return: {
                Value v = fr.stack.empty() ? Value(nullptr) : std::move(fr.stack.back());
                if (auto finished = deliver_return(std::move(v), false)) {
                    return *finished;
                }
                break;
            }

            case Op::Call:
            case Op::TailCall: {
                const bool is_tail = (ins.op == Op::TailCall);
                const CallSiteSpec& spec = code_chunk.calls[ins.a];
                const size_t argc = spec.argc;
                if (fr.stack.size() < argc + 1) {
                    return fail(general_error("bytecode: stack underflow"));
                }
                const size_t base = fr.stack.size() - argc - 1;
                Value func = std::move(fr.stack[base]);

                std::vector<Value> positional;
                positional.reserve(argc - spec.keywords.size());
                std::unordered_map<std::string, Value> kwargs;
                if (spec.keywords.empty()) {
                    for (size_t i = 0; i < argc; ++i) {
                        positional.push_back(std::move(fr.stack[base + 1 + i]));
                    }
                } else {
                    kwargs.reserve(spec.keywords.size());
                    size_t ki = 0;
                    for (size_t slot = 0; slot < argc; ++slot) {
                        if (ki < spec.keywords.size() &&
                            spec.keywords[ki].first == slot) {
                            kwargs.emplace(
                                code_chunk.symbols[spec.keywords[ki].second],
                                std::move(fr.stack[base + 1 + slot]));
                            ++ki;
                        } else {
                            positional.push_back(
                                std::move(fr.stack[base + 1 + slot]));
                        }
                    }
                }
                fr.stack.resize(base);

                // ---- User-defined procedure ----
                if (const auto* proc_ptr = func.as_procedure()) {
                    const auto& proc = *proc_ptr;
                    if (!proc) {
                        return fail(type_error("Cannot apply null procedure"));
                    }
                    auto bound = bind_procedure_env(
                        *proc, positional, kwargs, spec.location);
                    if (!bound) {
                        return fail(prepend_callee_frame(
                            std::move(bound).error(), proc->name, spec.location));
                    }
                    auto callee_chunk = ensure_procedure_chunk(*proc);
                    if (!callee_chunk) {
                        // Body is not a list form (atom) → evaluate directly.
                        auto v = eval_to_value(proc->body, *bound);
                        if (!v) {
                            return fail(prepend_callee_frame(
                                std::move(v).error(), proc->name, spec.location));
                        }
                        if (is_tail) {
                            if (auto finished = deliver_return(
                                    std::move(*v), ins.b != 0)) {
                                return *finished;
                            }
                        } else {
                            fr.stack.push_back(std::move(*v));
                        }
                        break;
                    }
                    if (is_tail) {
                        bool norm = fr.or_falsy_to_false || (ins.b != 0);
                        // Copy everything that lives in the outgoing chunk before
                        // dropping it: assigning owned_chunk may free `code_chunk`,
                        // which would leave `spec` dangling.
                        const SourceLocation site = spec.location;
                        const std::string callee_name = proc->name.value_or("");
                        fr.owned_chunk = std::move(callee_chunk);
                        fr.chunk = fr.owned_chunk.get();
                        fr.env = std::move(*bound);
                        fr.env_stack.clear();
                        fr.stack.clear();
                        fr.pc = 0;
                        fr.or_falsy_to_false = norm;
                        fr.proc_name = callee_name;
                        fr.call_site = site;
                    } else {
                        VMFrame& callee = state->push();
                        callee.owned_chunk = std::move(callee_chunk);
                        callee.chunk = callee.owned_chunk.get();
                        callee.env = std::move(*bound);
                        callee.pc = 0;
                        callee.proc_name = proc->name.value_or("");
                        callee.call_site = spec.location;
                    }
                    break;
                }

                // ---- Builtin or non-callable ----
                auto applied = apply_function(
                    func, positional, kwargs, fr.env, spec.location);
                if (!applied) {
                    return fail(std::move(applied).error());
                }
                if (!std::holds_alternative<Value>(*applied)) {
                    return fail(
                        general_error("bytecode: unexpected tail call from apply"));
                }
                Value result = std::move(std::get<Value>(*applied));
                if (is_tail) {
                    if (auto finished = deliver_return(
                            std::move(result), ins.b != 0)) {
                        return *finished;
                    }
                } else {
                    fr.stack.push_back(std::move(result));
                }
                break;
            }
        }
    }

    return Value(nullptr);
}

Result<Value> run_bytecode(const BytecodeChunk* chunk,
                           std::shared_ptr<Environment> env) {
    return run_bytecode_impl(chunk, nullptr, std::move(env));
}

Result<Value> run_bytecode(const std::shared_ptr<BytecodeChunk>& chunk,
                           std::shared_ptr<Environment> env) {
    std::shared_ptr<BytecodeChunk> owned = chunk;
    const BytecodeChunk* raw = owned.get();
    return run_bytecode_impl(raw, std::move(owned), std::move(env));
}

}  // namespace pml
