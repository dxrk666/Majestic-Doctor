#pragma once

#include "core/report_sanitizer.hpp"
#include "core/types.hpp"

#include <string>

namespace md {

// Builds a sanitized Markdown report ready for Discord / Majestic RP support forums or .txt export.
[[nodiscard]] std::string format_diagnostic_report_markdown(
    const DiagnosticReport& report,
    Language lang,
    const ReportSanitizer& sanitizer);

} // namespace md
