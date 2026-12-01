#include "core/text_utils.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <limits>
#include <sstream>

namespace md {

std::string wide_to_utf8(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }
    if (wide.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide.data(),
        static_cast<int>(wide.size()),
        nullptr,
        0,
        nullptr,
        nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    const int written = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide.data(),
        static_cast<int>(wide.size()),
        out.data(),
        needed,
        nullptr,
        nullptr);
    if (written <= 0) {
        return {};
    }
    return out;
}

std::wstring utf8_to_wide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    if (utf8.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return {};
    }
    const int needed = MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        nullptr,
        0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    const int written = MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        out.data(),
        needed);
    if (written <= 0) {
        return {};
    }
    return out;
}

std::string path_to_utf8(const std::filesystem::path& p) {
    return wide_to_utf8(p.wstring());
}

std::filesystem::path utf8_to_path(std::string_view utf8) {
    return std::filesystem::path(utf8_to_wide(utf8));
}

static char ascii_lower_char(char c) noexcept {
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

std::string to_lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(ascii_lower_char(c));
    }
    return out;
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (ascii_lower_char(a[i]) != ascii_lower_char(b[i])) {
            return false;
        }
    }
    return true;
}

bool icontains_ascii(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    const std::size_t limit = haystack.size() - needle.size();
    for (std::size_t i = 0; i <= limit; ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (ascii_lower_char(haystack[i + j]) != ascii_lower_char(needle[j])) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

bool istarts_with_ascii(std::string_view s, std::string_view prefix) noexcept {
    if (prefix.size() > s.size()) {
        return false;
    }
    return iequals_ascii(s.substr(0, prefix.size()), prefix);
}

bool iends_with_ascii(std::string_view s, std::string_view suffix) noexcept {
    if (suffix.size() > s.size()) {
        return false;
    }
    return iequals_ascii(s.substr(s.size() - suffix.size()), suffix);
}

std::string trim_ascii(std::string_view s) {
    std::size_t start = 0;
    while (start < s.size() &&
           (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start &&
           (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return std::string(s.substr(start, end - start));
}

std::vector<std::string> split_lines(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t nl = text.find('\n', start);
        std::string_view line = (nl == std::string_view::npos)
            ? text.substr(start)
            : text.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        lines.emplace_back(line);
        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
    }
    return lines;
}

PathCharCheck inspect_path_characters(const std::filesystem::path& p) {
    PathCharCheck res;
    const std::wstring ws = p.wstring();
    constexpr std::wstring_view kProblematicSpecials = L"#%!&;^~'\"@`";

    for (std::size_t i = 0; i < ws.size(); ++i) {
        const wchar_t wc = ws[i];
        if (wc > 127) {
            res.has_non_ascii = true;
        } else if (kProblematicSpecials.find(wc) != std::wstring_view::npos) {
            res.has_special_chars = true;
            const char ch = static_cast<char>(wc);
            if (res.offending_chars.find(ch) == std::string::npos) {
                if (!res.offending_chars.empty()) {
                    res.offending_chars += ' ';
                }
                res.offending_chars.push_back(ch);
            }
        }
    }
    return res;
}

FileReadResult read_text_file_bounded(
    const std::filesystem::path& p,
    std::size_t max_bytes,
    bool read_tail) {
    FileReadResult res;
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) || ec) {
        res.error = "File does not exist";
        return res;
    }
    if (!std::filesystem::is_regular_file(p, ec) || ec) {
        res.error = "Path is not a regular file";
        return res;
    }

    const auto fsize = std::filesystem::file_size(p, ec);
    if (ec) {
        res.error = "Failed to query file size";
        return res;
    }
    res.file_size = static_cast<std::uint64_t>(fsize);

    std::ifstream in(p, std::ios::in | std::ios::binary);
    if (!in.is_open()) {
        res.error = "Failed to open file for reading";
        return res;
    }

    std::size_t to_read = static_cast<std::size_t>(
        (std::min)(static_cast<std::uint64_t>(max_bytes), res.file_size));
    if (res.file_size > static_cast<std::uint64_t>(max_bytes)) {
        res.truncated = true;
        if (read_tail) {
            const auto offset = static_cast<std::streamoff>(res.file_size - to_read);
            in.seekg(offset, std::ios::beg);
        }
    }

    res.content.resize(to_read);
    if (to_read > 0) {
        in.read(res.content.data(), static_cast<std::streamsize>(to_read));
        const auto actually_read = in.gcount();
        if (actually_read < 0) {
            res.content.clear();
            res.error = "Failed while reading file";
            return res;
        }
        res.content.resize(static_cast<std::size_t>(actually_read));
    }

    // Strip UTF-8 BOM if present at start
    if (res.content.size() >= 3 &&
        static_cast<unsigned char>(res.content[0]) == 0xEF &&
        static_cast<unsigned char>(res.content[1]) == 0xBB &&
        static_cast<unsigned char>(res.content[2]) == 0xBF) {
        res.content.erase(0, 3);
    }

    // Basic UTF-16 LE BOM conversion if a log/XML was saved in UTF-16 LE
    if (res.content.size() >= 2 &&
        static_cast<unsigned char>(res.content[0]) == 0xFF &&
        static_cast<unsigned char>(res.content[1]) == 0xFE) {
        const std::size_t wchar_count = (res.content.size() - 2) / 2;
        std::wstring wide;
        wide.resize(wchar_count);
        for (std::size_t i = 0; i < wchar_count; ++i) {
            const auto lo = static_cast<unsigned char>(res.content[2 + i * 2]);
            const auto hi = static_cast<unsigned char>(res.content[3 + i * 2]);
            wide[i] = static_cast<wchar_t>(static_cast<std::uint16_t>(lo) |
                                           (static_cast<std::uint16_t>(hi) << 8u));
        }
        res.content = wide_to_utf8(wide);
    }

    res.ok = true;
    return res;
}

std::string format_bytes_gb(std::uint64_t bytes) {
    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    std::array<char, 64> buf{};
    std::snprintf(buf.data(), buf.size(), "%.1f GB", gb);
    return std::string(buf.data());
}

std::string current_local_timestamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::array<char, 64> buf{};
    std::snprintf(
        buf.data(),
        buf.size(),
        "%04u-%02u-%02u %02u:%02u:%02u",
        static_cast<unsigned>(st.wYear),
        static_cast<unsigned>(st.wMonth),
        static_cast<unsigned>(st.wDay),
        static_cast<unsigned>(st.wHour),
        static_cast<unsigned>(st.wMinute),
        static_cast<unsigned>(st.wSecond));
    return std::string(buf.data());
}

} // namespace md
