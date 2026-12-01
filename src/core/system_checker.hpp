#pragma once

#include "core/types.hpp"

#include <filesystem>
#include <vector>

namespace md {

// Probes live Windows system information (read-only):
// - GPU & dedicated VRAM via DXGI
// - RAM via GlobalMemoryStatusEx
// - Windows build via Registry (read-only)
// - Free disk space on system drive and GTA V drive via GetDiskFreeSpaceExW
// - Active overlay process names ONLY via CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
[[nodiscard]] SystemInfo probe_live_system_info(const std::filesystem::path& gta_dir);

// Pure diagnostic rule evaluation for SystemInfo (allows deterministic unit testing).
[[nodiscard]] std::vector<Finding> evaluate_system_info(const SystemInfo& info);

} // namespace md
