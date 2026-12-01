#include "core/report_sanitizer.hpp"
#include "core/path_discovery.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

namespace md {

namespace {

bool is_ascii_alpha(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool is_ascii_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

bool is_ascii_alnum(char c) noexcept {
    return is_ascii_alpha(c) || is_ascii_digit(c);
}

bool is_hex_digit(char c) noexcept {
    return is_ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool is_word_boundary_char(char c) noexcept {
    const auto uc = static_cast<unsigned char>(c);
    if (uc >= 128) {
        return false; // Part of UTF-8 multibyte character
    }
    return !is_ascii_alnum(c);
}

bool is_base64_token_char(char c) noexcept {
    return is_ascii_alnum(c) || c == '+' || c == '/' || c == '=' || c == '_' || c == '-';
}

// Replace all occurrences of `needle` (case-insensitive for ASCII) with `replacement`.
// If `require_boundaries` is true, match must be bounded by non-word chars or string edges.
std::string replace_all_icase(
    std::string_view input,
    std::string_view needle,
    std::string_view replacement,
    bool require_boundaries) {
    if (needle.empty() || needle.size() > input.size()) {
        return std::string(input);
    }

    std::string out;
    out.reserve(input.size());
    std::size_t pos = 0;
    while (pos < input.size()) {
        if (pos + needle.size() <= input.size() &&
            iequals_ascii(input.substr(pos, needle.size()), needle)) {
            bool ok = true;
            if (require_boundaries) {
                if (pos > 0 && !is_word_boundary_char(input[pos - 1])) {
                    ok = false;
                }
                if (ok && pos + needle.size() < input.size() &&
                    !is_word_boundary_char(input[pos + needle.size()])) {
                    ok = false;
                }
            }
            if (ok) {
                out.append(replacement);
                pos += needle.size();
                continue;
            }
        }
        out.push_back(input[pos]);
        ++pos;
    }
    return out;
}

// Masks any Windows user profile segment like `C:\Users\SomeName` or `D:/Users/SomeName`
// -> `C:\Users\<USER>` / `D:/Users/<USER>`.
std::string sanitize_generic_users_paths(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    std::size_t i = 0;
    const std::size_t n = input.size();

    while (i < n) {
        // Match [A-Za-z]:[/\]Users[/\]<username>
        if (i + 9 <= n && is_ascii_alpha(input[i]) && input[i + 1] == ':' &&
            (input[i + 2] == '\\' || input[i + 2] == '/')) {
            std::size_t p = i + 2;
            const char sep = input[p];
            while (p < n && (input[p] == '\\' || input[p] == '/')) {
                ++p;
            }
            if (p + 6 <= n && iequals_ascii(input.substr(p, 5), "users") &&
                (input[p + 5] == '\\' || input[p + 5] == '/')) {
                std::size_t ustart = p + 5;
                while (ustart < n && (input[ustart] == '\\' || input[ustart] == '/')) {
                    ++ustart;
                }
                if (ustart + 6 <= n && input.substr(ustart, 6) == "<USER>") {
                    out.append(input.substr(i, (ustart + 6) - i));
                    i = ustart + 6;
                    continue;
                }
                std::size_t uend = ustart;
                while (uend < n && input[uend] != '\\' && input[uend] != '/' &&
                       input[uend] != '\r' && input[uend] != '\n' &&
                       input[uend] != '"' && input[uend] != '\'' &&
                       input[uend] != '\t' && input[uend] != ' ' &&
                       input[uend] != ')' && input[uend] != ']' &&
                       input[uend] != '>' && input[uend] != ',' && input[uend] != ';') {
                    ++uend;
                }
                if (uend > ustart) {
                    const std::string_view seg = input.substr(ustart, uend - ustart);
                    // Keep built-in shared folders like Public / Default readable, anonymize personal accounts
                    if (!iequals_ascii(seg, "Public") &&
                        !iequals_ascii(seg, "Default") &&
                        !iequals_ascii(seg, "All Users") &&
                        seg != "<USER>") {
                        out.push_back(input[i]);
                        out.push_back(':');
                        out.push_back(sep);
                        out.append("Users");
                        out.push_back(sep);
                        out.append("<USER>");
                        i = uend;
                        continue;
                    }
                }
            }
        }
        out.push_back(input[i]);
        ++i;
    }
    return out;
}

bool preceded_by_version_marker(std::string_view text, std::size_t ip_start) {
    // Walk back over spaces, ':', '=', '_', '-'
    std::size_t p = ip_start;
    while (p > 0 && (text[p - 1] == ' ' || text[p - 1] == ':' || text[p - 1] == '=' ||
                     text[p - 1] == '_' || text[p - 1] == '-' || text[p - 1] == '\'' || text[p - 1] == '"')) {
        --p;
    }
    if (p == 0) {
        return false;
    }
    // Check single 'v' immediately before digits (e.g., v1.0.0.0)
    if (p == ip_start && (text[p - 1] == 'v' || text[p - 1] == 'V')) {
        if (p == 1 || !is_ascii_alnum(text[p - 2])) {
            return true;
        }
    }
    std::size_t word_start = p;
    while (word_start > 0 && is_ascii_alpha(text[word_start - 1])) {
        --word_start;
    }
    const std::string_view word = text.substr(word_start, p - word_start);
    return iequals_ascii(word, "v") ||
           iequals_ascii(word, "ver") ||
           iequals_ascii(word, "version") ||
           iequals_ascii(word, "build") ||
           iequals_ascii(word, "gta") ||
           iequals_ascii(word, "reshade") ||
           iequals_ascii(word, "rpf") ||
           iequals_ascii(word, "driver") ||
           iequals_ascii(word, "fileversion") ||
           iequals_ascii(word, "productversion");
}

// Masks valid IPv4 addresses (0-255.0-255.0-255.0-255) as <IP>, skipping software versions.
std::string sanitize_ipv4(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    std::size_t i = 0;
    const std::size_t n = input.size();

    while (i < n) {
        if (is_ascii_digit(input[i]) &&
            (i == 0 || (!is_ascii_alnum(input[i - 1]) && input[i - 1] != '.'))) {
            std::size_t p = i;
            bool valid_ip = true;
            for (int octet = 0; octet < 4; ++octet) {
                if (octet > 0) {
                    if (p >= n || input[p] != '.') {
                        valid_ip = false;
                        break;
                    }
                    ++p;
                }
                const std::size_t dstart = p;
                int val = 0;
                while (p < n && is_ascii_digit(input[p]) && (p - dstart) < 4) {
                    val = val * 10 + (input[p] - '0');
                    ++p;
                }
                const std::size_t dlen = p - dstart;
                if (dlen == 0 || dlen > 3 || val > 255) {
                    valid_ip = false;
                    break;
                }
                // Reject leading zero like 01.02.03.04 unless single '0'
                if (dlen > 1 && input[dstart] == '0') {
                    valid_ip = false;
                    break;
                }
            }
            if (valid_ip &&
                (p == n || (!is_ascii_alnum(input[p]) && input[p] != '.')) &&
                !preceded_by_version_marker(input, i)) {
                out.append("<IP>");
                i = p;
                continue;
            }
        }
        out.push_back(input[i]);
        ++i;
    }
    return out;
}

bool is_secret_key_word(std::string_view word) noexcept {
    return iequals_ascii(word, "token") ||
           iequals_ascii(word, "access_token") ||
           iequals_ascii(word, "refresh_token") ||
           iequals_ascii(word, "auth_token") ||
           iequals_ascii(word, "auth") ||
           iequals_ascii(word, "authorization") ||
           iequals_ascii(word, "bearer") ||
           iequals_ascii(word, "session") ||
           iequals_ascii(word, "session_id") ||
           iequals_ascii(word, "ticket") ||
           iequals_ascii(word, "secret") ||
           iequals_ascii(word, "apikey") ||
           iequals_ascii(word, "api_key") ||
           iequals_ascii(word, "password") ||
           iequals_ascii(word, "cookie");
}

bool is_canonical_uuid(std::string_view tok) noexcept {
    if (tok.size() != 36) {
        return false;
    }
    for (std::size_t i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (tok[i] != '-') {
                return false;
            }
        } else if (!is_hex_digit(tok[i])) {
            return false;
        }
    }
    return true;
}

bool looks_like_base64_or_secret_token(std::string_view tok) noexcept {
    // Never touch short tokens, canonical UUIDs (e.g. crash report IDs),
    // or 0x-prefixed error codes / crashdump addresses (<= 16 hex digits).
    if (tok.size() < 24 || is_canonical_uuid(tok)) {
        return false;
    }
    if (tok.size() >= 3 && tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')) {
        bool all_hex = true;
        for (std::size_t i = 2; i < tok.size(); ++i) {
            if (!is_hex_digit(tok[i])) {
                all_hex = false;
                break;
            }
        }
        if (all_hex) {
            // Preserve <= 16 hex digits (32-bit/64-bit addresses & error codes), redact >= 32 hex digits
            return (tok.size() - 2) >= 32;
        }
    }

    // Check pure long hex string (>= 32 hex digits)
    bool all_hex = true;
    for (char c : tok) {
        if (!is_hex_digit(c)) {
            all_hex = false;
            break;
        }
    }
    if (all_hex) {
        return tok.size() >= 32;
    }

    // Do not mask ALL_CAPS_ERROR_CONSTANTS (e.g., ERR_MEM_EMBEDDEDALLOC_ALLOC)
    bool has_lower = false;
    bool has_upper = false;
    bool has_digit = false;
    bool has_b64_sym = false;
    bool has_underscore = false;
    bool has_slash = false;
    for (char c : tok) {
        if (c >= 'a' && c <= 'z') has_lower = true;
        else if (c >= 'A' && c <= 'Z') has_upper = true;
        else if (c >= '0' && c <= '9') has_digit = true;
        else if (c == '+' || c == '=') has_b64_sym = true;
        else if (c == '/') has_slash = true;
        else if (c == '_') has_underscore = true;
    }

    // Avoid mistaking UNIX-style paths with slashes if there are no digits/padding
    if (has_slash && !has_digit && !has_b64_sym) {
        return false;
    }

    // Classic Base64 with '+' or '=' padding and mixed alphanumeric characters
    if (has_b64_sym && (has_lower || has_upper) && has_digit) {
        return true;
    }

    // Long high-entropy base64url / opaque token (>= 28 chars with upper + lower + digits)
    if (tok.size() >= 28 && has_lower && has_upper && has_digit && !has_slash) {
        // Avoid masking filenames/identifiers with multiple underscores unless very long
        if (!has_underscore || tok.size() >= 36) {
            return true;
        }
    }

    return false;
}

std::string sanitize_tokens(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    std::size_t i = 0;
    const std::size_t n = input.size();

    while (i < n) {
        // 1. Check JWT: eyJ[b64].[b64].[b64]
        if (i + 20 < n && input.substr(i, 3) == "eyJ" &&
            (i == 0 || !is_ascii_alnum(input[i - 1]))) {
            std::size_t p = i;
            int dots = 0;
            while (p < n && (is_base64_token_char(input[p]) || input[p] == '.')) {
                if (input[p] == '.') {
                    ++dots;
                }
                ++p;
            }
            if (dots == 2 && (p - i) >= 30) {
                out.append("<REDACTED_TOKEN>");
                i = p;
                continue;
            }
        }

        // 2. Check key=value / key: value secret patterns (e.g., token=..., Bearer ...)
        if (is_ascii_alpha(input[i]) && (i == 0 || !is_ascii_alnum(input[i - 1]))) {
            std::size_t k_end = i;
            while (k_end < n && (is_ascii_alnum(input[k_end]) || input[k_end] == '_')) {
                ++k_end;
            }
            const std::string_view key = input.substr(i, k_end - i);
            if (is_secret_key_word(key)) {
                std::size_t p = k_end;
                bool matched_sep = false;
                if (iequals_ascii(key, "bearer")) {
                    if (p < n && (input[p] == ' ' || input[p] == '\t')) {
                        matched_sep = true;
                        while (p < n && (input[p] == ' ' || input[p] == '\t')) {
                            ++p;
                        }
                    }
                } else {
                    while (p < n && (input[p] == ' ' || input[p] == '\t')) {
                        ++p;
                    }
                    if (p < n && (input[p] == '=' || input[p] == ':')) {
                        matched_sep = true;
                        ++p;
                        while (p < n && (input[p] == ' ' || input[p] == '\t')) {
                            ++p;
                        }
                        if (p + 7 <= n && iequals_ascii(input.substr(p, 6), "bearer") &&
                            (input[p + 6] == ' ' || input[p + 6] == '\t')) {
                            p += 6;
                            while (p < n && (input[p] == ' ' || input[p] == '\t')) {
                                ++p;
                            }
                        }
                    }
                }
                if (matched_sep && p < n) {
                    char quote = '\0';
                    if (input[p] == '"' || input[p] == '\'') {
                        quote = input[p++];
                    }
                    const std::size_t v_start = p;
                    while (p < n && (is_base64_token_char(input[p]) || input[p] == '.')) {
                        ++p;
                    }
                    const std::size_t v_len = p - v_start;
                    const std::string_view val = input.substr(v_start, v_len);
                    // Preserve short 0x error codes even if placed after a key
                    const bool is_short_0x = (val.size() >= 3 && val.size() <= 18 &&
                                              val[0] == '0' && (val[1] == 'x' || val[1] == 'X'));
                    if (v_len >= 12 && !is_short_0x && val != "<REDACTED_TOKEN>") {
                        out.append(input.substr(i, v_start - i));
                        out.append("<REDACTED_TOKEN>");
                        if (quote != '\0' && p < n && input[p] == quote) {
                            out.push_back(quote);
                            ++p;
                        }
                        i = p;
                        continue;
                    }
                }
            }
        }

        // 3. Standalone long hex / base64 tokens
        if (is_base64_token_char(input[i]) &&
            (i == 0 || !is_base64_token_char(input[i - 1]))) {
            // Skip tokens that are path segments (preceded or followed by '\' or file extension like '.dll')
            const bool path_like_prefix = (i > 0 && input[i - 1] == '\\');
            std::size_t t_end = i;
            while (t_end < n && is_base64_token_char(input[t_end])) {
                ++t_end;
            }
            const std::string_view tok = input.substr(i, t_end - i);
            const bool is_file_ext_suffix = (t_end + 1 < n && input[t_end] == '.' && is_ascii_alpha(input[t_end + 1]));
            const bool path_like_suffix = (t_end < n && input[t_end] == '\\') || is_file_ext_suffix;
            if (!path_like_prefix && !path_like_suffix && looks_like_base64_or_secret_token(tok)) {
                out.append("<REDACTED_TOKEN>");
                i = t_end;
                continue;
            }
            out.append(tok);
            i = t_end;
            continue;
        }

        out.push_back(input[i]);
        ++i;
    }
    return out;
}

} // namespace

ReportSanitizer::ReportSanitizer(SanitizerContext ctx) : ctx_(std::move(ctx)) {
    if (!ctx_.profile_path.empty()) {
        std::filesystem::path p = utf8_to_path(ctx_.profile_path);
        profile_leaf_ = path_to_utf8(p.filename());
    }
}

SanitizerContext ReportSanitizer::detect_system_context() {
    SanitizerContext ctx;
    if (const auto profile = get_known_folder_path_profile(); profile.has_value()) {
        ctx.profile_path = path_to_utf8(*profile);
    }

    std::array<wchar_t, 256> uname{};
    DWORD len = static_cast<DWORD>(uname.size());
    if (GetUserNameW(uname.data(), &len) != 0 && len > 1) {
        ctx.username = wide_to_utf8(std::wstring_view(uname.data(), static_cast<std::size_t>(len - 1)));
    }
    return ctx;
}

std::string ReportSanitizer::sanitize(std::string_view text) const {
    std::string result(text);

    // 1. Replace exact profile path (both '\' and '/' variants)
    if (!ctx_.profile_path.empty()) {
        std::string drive_prefix = "C:\\Users\\<USER>";
        if (ctx_.profile_path.size() >= 2 && ctx_.profile_path[1] == ':') {
            drive_prefix[0] = ctx_.profile_path[0];
        }
        result = replace_all_icase(result, ctx_.profile_path, drive_prefix, false);

        std::string fwd_profile = ctx_.profile_path;
        std::replace(fwd_profile.begin(), fwd_profile.end(), '\\', '/');
        std::string fwd_repl = drive_prefix;
        std::replace(fwd_repl.begin(), fwd_repl.end(), '\\', '/');
        if (fwd_profile != ctx_.profile_path) {
            result = replace_all_icase(result, fwd_profile, fwd_repl, false);
        }
    }

    // 2. Replace generic X:\Users\<Name> paths
    result = sanitize_generic_users_paths(result);

    // 3. Replace standalone username / profile folder name
    auto redact_user_token = [&result](const std::string& name) {
        if (name.size() < 2 || name == "<USER>") {
            return;
        }
        result = replace_all_icase(result, name, "<USER>", true);
    };
    redact_user_token(ctx_.username);
    if (!profile_leaf_.empty() && !iequals_ascii(profile_leaf_, ctx_.username)) {
        redact_user_token(profile_leaf_);
    }

    // 4. Mask IPv4 addresses (preserving version numbers)
    result = sanitize_ipv4(result);

    // 5. Mask long hex/base64/JWT tokens (preserving short 0x error codes & crashdump addresses)
    result = sanitize_tokens(result);

    return result;
}

} // namespace md
