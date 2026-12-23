#pragma once

// ==========================================================================================================================================================================================================================================═
// PML Bytecode — compiled chunks and stack VM for the evaluator hot path
// ==========================================================================================================================================================================================================================================═

#include "environment.h"
#include "evaluator.h"

#include <memory>

namespace pml {

struct BytecodeChunk;

/// Return a compiled chunk for an AST list, compiling and caching on first use.
/// `lazy` defers compilation until the node has been evaluated at least twice
/// (used on the general evaluation path so one-shot AST nodes stay on the tree
/// evaluator).  The returned pointer is owned by the list node's cache (or the
/// arena that owns the node) and stays valid while the AST node is alive.
[[nodiscard]] const BytecodeChunk* get_compiled_chunk(
    const std::shared_ptr<ListExpr>& list, bool lazy = false);

/// Same as get_compiled_chunk() but with shared ownership where available, so
/// the caller can keep the chunk alive for the whole run even if a concurrent
/// context invalidation drops the AST cache entry.
[[nodiscard]] std::shared_ptr<BytecodeChunk> get_compiled_chunk_owned(
    const std::shared_ptr<ListExpr>& list, bool lazy = false);

/// Ensure the procedure's body chunk is compiled with its parameter frame
/// modelled for static variable references.  Returns an owning pointer.
[[nodiscard]] std::shared_ptr<BytecodeChunk> ensure_procedure_chunk(
    const Procedure& proc);

/// Execute a compiled chunk in the given environment.
[[nodiscard]] Result<Value> run_bytecode(
    const BytecodeChunk* chunk,
    std::shared_ptr<Environment> env);

/// Execute a chunk the caller owns; the root frame holds it for the whole run.
[[nodiscard]] Result<Value> run_bytecode(
    const std::shared_ptr<BytecodeChunk>& chunk,
    std::shared_ptr<Environment> env);

}  // namespace pml
