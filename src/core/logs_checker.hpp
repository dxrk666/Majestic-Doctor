#pragma once

#include "core/types.hpp"

#include <optional>
#include <string_view>
#include <vector>

namespace md {

// Parses filenames of the form:
//   majestic_<branch>_<ver>_<platform>_<0xAddr>_<timestamp>.dmp
// Never reads file contents.
[[nodiscard]] std::optional<CrashDumpRecord> parse_crashdump_filename(std::string_view filename);

struct LogsCheckResult {
    LogArtifactsSummary summary;
    std::vector<Finding> findings;
};

[[nodiscard]] LogsCheckResult run_logs_checks(const DiagnosticPaths& paths);

} // namespace md
