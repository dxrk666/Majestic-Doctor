#pragma once

#include "core/types.hpp"

#include <vector>

namespace md {

struct PathIntegrityResult {
    MajesticJsonSummary majestic_json;
    std::vector<Finding> findings;
};

[[nodiscard]] PathIntegrityResult run_path_integrity_checks(const DiagnosticPaths& paths);

} // namespace md
