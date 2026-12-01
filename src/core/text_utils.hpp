#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace md {

[[nodiscard]] std::string wide_to_utf8(std::wstring_view wide);
[[nodiscard]] std::wstring utf8_to_wide(std::string_view utf8);
[[nodiscard]] std::string path_to_utf8(const std::filesystem::path& p);
[[nodiscard]] std::filesystem::path utf8_to_path(std::string_view utf8);

[[nodiscard]] std::string to_lower_ascii(std::string_view s);
[[nodiscard]] bool iequals_ascii(std::string_view a, std::string_view b) noexcept;
[[nodiscard]] bool icontains_ascii(std::string_view haystack, std::string_view needle) noexcept;
[[nodiscard]] bool istarts_with_ascii(std::string_view s, std::string_view prefix) noexcept;
[[nodiscard]] bool iends_with_ascii(std::string_view s, std::string_view suffix) noexcept;

[[nodiscard]] std::string trim_ascii(std::string_view s);
[[nodiscard]] std::vector<std::string> split_lines(std::string_view text);

// Checks whether a filesystem path contains non-ASCII characters (e.g. Cyrillic)
// or problematic special characters like #, %, !, &, ;, ^, ~.
struct PathCharCheck {
    bool has_non_ascii = false;
    bool has_special_chars = false;
    std::string offending_chars;
};
[[nodiscard]] PathCharCheck inspect_path_characters(const std::filesystem::path& p);

// Read-only bounded file reading utilities.
// Reads up to max_bytes. If the file is larger than max_bytes and read_tail is true,
// reads the last max_bytes bytes (ideal for large client/ReShade logs).
struct FileReadResult {
    bool ok = false;
    bool truncated = false;
    std::uint64_t file_size = 0;
    std::string content;
    std::string error;
};
[[nodiscard]] FileReadResult read_text_file_bounded(
    const std::filesystem::path& p,
    std::size_t max_bytes = 4u * 1024u * 1024u,
    bool read_tail = true);

[[nodiscard]] std::string format_bytes_gb(std::uint64_t bytes);
[[nodiscard]] std::string current_local_timestamp();

} // namespace md
