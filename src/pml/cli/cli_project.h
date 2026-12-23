#pragma once

namespace pml {

/// Entry point for `pml project <build|validate|describe|preview|inspect|init>`.
/// `argv[0]` is the executable, `argv[1]` is "project".
int run_project_cli(int argc, char* argv[]);

} // namespace pml