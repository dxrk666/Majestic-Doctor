#pragma once

#include "core/types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace md {

// Queries known Windows folders dynamically via SHGetKnownFolderPath (never hardcodes username).
[[nodiscard]] std::optional<std::filesystem::path> get_known_folder_path_roaming_appdata();
[[nodiscard]] std::optional<std::filesystem::path> get_known_folder_path_documents();
[[nodiscard]] std::optional<std::filesystem::path> get_known_folder_path_profile();
[[nodiscard]] std::optional<std::filesystem::path> get_known_folder_path_program_data();
[[nodiscard]] std::optional<std::filesystem::path> get_known_folder_path_fonts();

// Finds the most recently modified file in `dir` matching `prefix` and `suffix` (ASCII case-insensitive).
[[nodiscard]] std::optional<std::filesystem::path> find_latest_log_file(
    const std::filesystem::path& logs_dir,
    std::string_view prefix,
    std::string_view suffix);

// Fallback: extracts "Game path: <path>" from the latest client_*.log in `logs_dir`.
[[nodiscard]] std::optional<std::filesystem::path> extract_game_path_from_client_logs(
    const std::filesystem::path& logs_dir);

// Discovers default paths for GTA V Legacy, settings.xml, and Majestic Multiplayer directory.
[[nodiscard]] DiagnosticPaths discover_default_paths();

} // namespace md
