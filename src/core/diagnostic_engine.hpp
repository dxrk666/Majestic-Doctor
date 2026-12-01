#pragma once

#include "core/types.hpp"

#include <optional>

namespace md {

struct DiagnosticOptions {
    // Optional pre-populated SystemInfo for deterministic unit tests.
    // When empty, probe_live_system_info() is used.
    std::optional<SystemInfo> override_system_info;
};

[[nodiscard]] DiagnosticReport run_full_diagnostics(
    const DiagnosticPaths& paths,
    const DiagnosticOptions& options = {});

} // namespace md
