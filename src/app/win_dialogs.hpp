#pragma once

#include <Windows.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace md::ui {

[[nodiscard]] std::optional<std::filesystem::path> pick_folder_dialog(
    HWND owner,
    std::string_view title_utf8,
    const std::filesystem::path& initial_dir);

[[nodiscard]] std::optional<std::filesystem::path> pick_xml_file_dialog(
    HWND owner,
    std::string_view title_utf8,
    const std::filesystem::path& initial_file);

// Opens standard Windows Save dialog and writes UTF-8 text ONLY to the user-selected file.
// Returns the chosen file path if saved successfully, std::nullopt if cancelled or failed.
struct SaveReportOutcome {
    bool cancelled = false;
    bool ok = false;
    std::filesystem::path saved_path;
};
[[nodiscard]] SaveReportOutcome save_text_report_dialog(
    HWND owner,
    std::string_view title_utf8,
    std::string_view default_filename_utf8,
    std::string_view utf8_content);

[[nodiscard]] bool copy_utf8_to_clipboard(HWND owner, std::string_view utf8_text);

// Opens an existing directory in Windows Explorer (strictly validates is_directory first).
[[nodiscard]] bool open_folder_in_explorer(HWND owner, const std::filesystem::path& dir);

} // namespace md::ui
