#pragma once

// Single source of truth for the PML version string (derived from the
// project(VERSION ...) declaration in the top-level CMakeLists.txt).

#ifndef PML_VERSION
#define PML_VERSION "0.4.0"
#endif

namespace pml {
inline constexpr const char* kVersion = PML_VERSION;
}  // namespace pml
