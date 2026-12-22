// ==========================================================================================================================================================================================================================================═
// PML Output Path Resolution — Implementation
// ==========================================================================================================================================================================================================================================═

#include "pml/graphics/output_path.h"

#include "pml/api/context.h"

#include <filesystem>
#include <system_error>

namespace pml {

namespace fs = std::filesystem;

std::string absolute_path(const std::string& path) {
    if (path.empty()) {
        return {};
    }
    fs::path p(path);
    if (p.is_relative()) {
        std::error_code ec;
        const fs::path cwd = fs::current_path(ec);
        if (!ec) {
            p = cwd / p;
        }
    }
    return p.lexically_normal().string();
}

namespace {

bool has_parent_reference(const fs::path& p) {
    for (const auto& part : p) {
        if (part == "..") {
            return true;
        }
    }
    return false;
}

}  // namespace

Result<std::string> resolve_output_path(const std::string& filename) {
    if (filename.empty()) {
        return std::unexpected(resource_error("output path is empty"));
    }

    const PMLContext& ctx = PMLContext::current();
    const fs::path p(filename);
    fs::path resolved;

    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        resolved = fs::path(absolute_path(filename));
    } else if (!ctx.output_dir.empty()) {
        const fs::path out_dir(absolute_path(ctx.output_dir));
        const fs::path rel = p.lexically_normal();
        if (has_parent_reference(rel)) {
            return std::unexpected(
                resource_error("output path escapes output directory: " + filename));
        }
        resolved = (out_dir / rel).lexically_normal();
    } else {
        const fs::path base = ctx.source_dir.empty()
                                  ? fs::path(absolute_path("."))
                                  : fs::path(absolute_path(ctx.source_dir));
        resolved = (base / p).lexically_normal();
    }

    return resolved.string();
}

Result<std::string> prepare_output_path(const std::string& filename) {
    auto resolved = resolve_output_path(filename);
    if (!resolved) {
        return std::unexpected(std::move(resolved).error());
    }

    const fs::path parent = fs::path(*resolved).parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        fs::create_directories(parent, ec);
        if (ec) {
            return std::unexpected(resource_error(
                "failed to create output directory: " + parent.string() + ": " + ec.message()));
        }
    }

    return resolved;
}

}  // namespace pml
