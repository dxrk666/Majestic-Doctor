#pragma once

#include "core/types.hpp"

#include <vector>

namespace md {

struct SettingsCheckResult {
    SettingsSummary summary;
    std::vector<Finding> findings;
};

[[nodiscard]] SettingsCheckResult run_settings_checks(
    const std::filesystem::path& settings_xml_path,
    bool has_majestic_upscaler,
    const GpuInfo& gpu_info);

} // namespace md
