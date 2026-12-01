#pragma once

#include "core/types.hpp"

#include <vector>

namespace md {

struct ModsCheckResult {
    std::vector<ModLocationInfo> locations;
    bool has_any_majestic_upscaler = false;
    bool has_any_reshade = false;
    std::vector<Finding> findings;
};

[[nodiscard]] ModsCheckResult run_mods_checks(
    const DiagnosticPaths& paths,
    const GpuInfo& gpu_info);

} // namespace md
