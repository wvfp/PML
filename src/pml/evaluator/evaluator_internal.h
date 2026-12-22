#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Evaluator — internal helpers shared between the tree evaluator and the
// bytecode compiler/VM.  Not part of the public API.
// ==========================================================================================================================================================================================================================================═

#include "environment.h"
#include "evaluator.h"

#include <string>
#include <vector>

namespace pml {

struct ParseParamsResult {
    std::vector<std::string> params;
    std::string dot_rest_name;
    bool saw_dot = false;
    bool saw_ampersand = false;
    ParamInfo pinfo;
};

/// Parse a list of parameter expressions (from lambda or define shorthand).
[[nodiscard]] Result<ParseParamsResult> parse_lambda_params(
    const std::vector<Expr>& param_exprs);

/// Wrap body expressions into a single heap-cloned Expr.
[[nodiscard]] Expr make_body_from_vector(const std::vector<Expr>& body_exprs);

/// Build the call frame environment for a user Procedure.
[[nodiscard]] Result<std::shared_ptr<Environment>> bind_procedure_env(
    const Procedure& proc,
    const std::vector<Value>& args,
    const std::unordered_map<std::string, Value>& kwargs,
    SourceLocation call_site);

/// Symbol lookup including module-qualified `prefix/member` access.
[[nodiscard]] Result<Value> lookup_symbol(
    const std::shared_ptr<Environment>& env, const std::string& name);

/// Tree-walking fallback for a list form (does not consult the bytecode cache).
[[nodiscard]] Result<EvalResult> evaluate_list_tree_impl(
    const ListExpr& list, std::shared_ptr<Environment> env);

/// Special-form registry introspection (used by the bytecode compiler).
[[nodiscard]] bool is_special_form_name(const std::string& name);
[[nodiscard]] bool is_special_form_overridden(const std::string& name);
[[nodiscard]] uint32_t special_form_generation();

}  // namespace pml
