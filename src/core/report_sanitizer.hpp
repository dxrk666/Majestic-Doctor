#pragma once

#include <string>
#include <string_view>

namespace md {

struct SanitizerContext {
    std::string username;
    std::string profile_path;
};

class ReportSanitizer {
public:
    explicit ReportSanitizer(SanitizerContext ctx = detect_system_context());

    [[nodiscard]] static SanitizerContext detect_system_context();
    [[nodiscard]] std::string sanitize(std::string_view text) const;

private:
    SanitizerContext ctx_;
    std::string profile_leaf_;
};

} // namespace md
