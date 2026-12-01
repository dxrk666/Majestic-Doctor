#include "core/path_discovery.hpp"
#include "core/json_parser.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>
#include <KnownFolders.h>
#include <ShlObj.h>

#include <algorithm>
#include <vector>

namespace md {

namespace {

std::optional<std::filesystem::path> query_known_folder(REFKNOWNFOLDERID folder_id) {
    PWSTR raw_path = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, nullptr, &raw_path);
    if (FAILED(hr) || raw_path == nullptr) {
        if (raw_path != nullptr) {
            CoTaskMemFree(raw_path);
        }
        return std::nullopt;
    }
    std::filesystem::path result(raw_path);
    CoTaskMemFree(raw_path);
    return result;
}

std::optional<std::wstring> read_registry_string(
    HKEY root,
    const wchar_t* subkey,
    const wchar_t* value_name) {
    HKEY hkey = nullptr;
    const LONG open_res = RegOpenKeyExW(root, subkey, 0, KEY_READ, &hkey);
    if (open_res != ERROR_SUCCESS || hkey == nullptr) {
        return std::nullopt;
    }

    DWORD type = 0;
    DWORD size_bytes = 0;
    LONG query_res = RegQueryValueExW(hkey, value_name, nullptr, &type, nullptr, &size_bytes);
    if (query_res != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || size_bytes == 0) {
        RegCloseKey(hkey);
        return std::nullopt;
    }

    // Add extra space for guaranteed null termination
    const std::size_t wchar_count = static_cast<std::size_t>(size_bytes / sizeof(wchar_t)) + 2u;
    std::wstring buf(wchar_count, L'\0');
    DWORD read_bytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    query_res = RegQueryValueExW(
        hkey,
        value_name,
        nullptr,
        &type,
        reinterpret_cast<LPBYTE>(buf.data()),
        &read_bytes);
    RegCloseKey(hkey);
    if (query_res != ERROR_SUCCESS) {
        return std::nullopt;
    }

    const std::size_t nul_pos = buf.find(L'\0');
    if (nul_pos != std::wstring::npos) {
        buf.resize(nul_pos);
    }
    if (buf.empty()) {
        return std::nullopt;
    }
    return buf;
}

bool looks_like_gta_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (dir.empty() || !std::filesystem::exists(dir, ec) || ec) {
        return false;
    }
    if (!std::filesystem::is_directory(dir, ec) || ec) {
        return false;
    }
    return std::filesystem::exists(dir / L"GTA5.exe", ec) ||
           std::filesystem::exists(dir / L"GTA5_Enhanced.exe", ec);
}

bool is_legacy_gta_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    return !dir.empty() && std::filesystem::exists(dir / L"GTA5.exe", ec) && !ec;
}

std::optional<std::filesystem::path> discover_gta_via_steam_libraries(const std::filesystem::path& steam_root) {
    std::vector<std::filesystem::path> library_roots;
    library_roots.push_back(steam_root);

    const auto vdf_path = steam_root / L"steamapps" / L"libraryfolders.vdf";
    const auto vdf_read = read_text_file_bounded(vdf_path, 512u * 1024u, false);
    if (vdf_read.ok) {
        for (const auto& line : split_lines(vdf_read.content)) {
            if (!icontains_ascii(line, "\"path\"")) {
                continue;
            }
            const std::size_t key_pos = line.find("\"path\"");
            if (key_pos == std::string::npos) {
                continue;
            }
            const std::size_t first_q = line.find('"', key_pos + 6);
            if (first_q == std::string::npos) {
                continue;
            }
            const std::size_t second_q = line.find('"', first_q + 1);
            if (second_q == std::string::npos || second_q <= first_q + 1) {
                continue;
            }
            std::string raw = line.substr(first_q + 1, second_q - first_q - 1);
            // Unescape double backslashes in VDF
            std::string unescaped;
            unescaped.reserve(raw.size());
            for (std::size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') {
                    unescaped.push_back('\\');
                    ++i;
                } else {
                    unescaped.push_back(raw[i]);
                }
            }
            if (!unescaped.empty()) {
                library_roots.push_back(utf8_to_path(unescaped));
            }
        }
    }

    for (const auto& lib : library_roots) {
        const auto candidate = lib / L"steamapps" / L"common" / L"Grand Theft Auto V";
        if (is_legacy_gta_dir(candidate)) {
            return candidate;
        }
    }
    for (const auto& lib : library_roots) {
        const auto candidate = lib / L"steamapps" / L"common" / L"Grand Theft Auto V Legacy";
        if (is_legacy_gta_dir(candidate)) {
            return candidate;
        }
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> discover_gta_via_epic_manifests() {
    const auto prog_data = get_known_folder_path_program_data();
    if (!prog_data.has_value()) {
        return std::nullopt;
    }
    const auto manifests_dir = *prog_data / L"Epic" / L"EpicGamesLauncher" / L"Data" / L"Manifests";
    std::error_code ec;
    if (!std::filesystem::exists(manifests_dir, ec) || ec) {
        return std::nullopt;
    }
    for (const auto& entry : std::filesystem::directory_iterator(manifests_dir, ec)) {
        if (ec) {
            break;
        }
        if (!entry.is_regular_file(ec) || ec) {
            continue;
        }
        const std::string ext = to_lower_ascii(path_to_utf8(entry.path().extension()));
        if (ext != ".item") {
            continue;
        }
        const auto read_res = read_text_file_bounded(entry.path(), 256u * 1024u, false);
        if (!read_res.ok) {
            continue;
        }
        const auto parsed = parse_json(read_res.content);
        if (!parsed.ok || !parsed.root.is_object()) {
            continue;
        }
        const auto* install_loc = parsed.root.find("InstallLocation");
        const auto* launch_exe = parsed.root.find("LaunchExecutable");
        const auto* display_name = parsed.root.find("DisplayName");
        if (!install_loc || !install_loc->is_string()) {
            continue;
        }
        bool is_gtav = false;
        if (launch_exe && launch_exe->is_string() &&
            icontains_ascii(*launch_exe->as_string(), "GTA5.exe")) {
            is_gtav = true;
        } else if (display_name && display_name->is_string() &&
                   icontains_ascii(*display_name->as_string(), "Grand Theft Auto V") &&
                   !icontains_ascii(*display_name->as_string(), "Enhanced")) {
            is_gtav = true;
        }
        if (is_gtav) {
            const auto candidate = utf8_to_path(*install_loc->as_string());
            if (looks_like_gta_dir(candidate)) {
                return candidate;
            }
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<std::filesystem::path> get_known_folder_path_roaming_appdata() {
    return query_known_folder(FOLDERID_RoamingAppData);
}

std::optional<std::filesystem::path> get_known_folder_path_documents() {
    return query_known_folder(FOLDERID_Documents);
}

std::optional<std::filesystem::path> get_known_folder_path_profile() {
    return query_known_folder(FOLDERID_Profile);
}

std::optional<std::filesystem::path> get_known_folder_path_program_data() {
    return query_known_folder(FOLDERID_ProgramData);
}

std::optional<std::filesystem::path> get_known_folder_path_fonts() {
    return query_known_folder(FOLDERID_Fonts);
}

std::optional<std::filesystem::path> find_latest_log_file(
    const std::filesystem::path& logs_dir,
    std::string_view prefix,
    std::string_view suffix) {
    std::error_code ec;
    if (logs_dir.empty() || !std::filesystem::exists(logs_dir, ec) || ec) {
        return std::nullopt;
    }

    struct Candidate {
        std::filesystem::path path;
        std::filesystem::file_time_type mtime;
        std::string name_lower;
    };

    std::vector<Candidate> matches;
    for (const auto& entry : std::filesystem::directory_iterator(logs_dir, ec)) {
        if (ec) {
            break;
        }
        if (!entry.is_regular_file(ec) || ec) {
            continue;
        }
        const std::string fname = path_to_utf8(entry.path().filename());
        if (istarts_with_ascii(fname, prefix) && iends_with_ascii(fname, suffix)) {
            std::error_code time_ec;
            const auto mtime = entry.last_write_time(time_ec);
            if (!time_ec) {
                matches.push_back(Candidate{entry.path(), mtime, to_lower_ascii(fname)});
            }
        }
    }

    if (matches.empty()) {
        return std::nullopt;
    }

    const auto best = std::max_element(
        matches.begin(),
        matches.end(),
        [](const Candidate& a, const Candidate& b) {
            if (a.mtime != b.mtime) {
                return a.mtime < b.mtime;
            }
            return a.name_lower < b.name_lower;
        });
    return best->path;
}

std::optional<std::filesystem::path> extract_game_path_from_client_logs(
    const std::filesystem::path& logs_dir) {
    const auto latest_client = find_latest_log_file(logs_dir, "client_", ".log");
    if (!latest_client.has_value()) {
        return std::nullopt;
    }
    const auto read_res = read_text_file_bounded(*latest_client, 2u * 1024u * 1024u, false);
    if (!read_res.ok) {
        return std::nullopt;
    }

    constexpr std::string_view kMarker = "game path:";
    for (const auto& line : split_lines(read_res.content)) {
        const std::string lower = to_lower_ascii(line);
        const std::size_t pos = lower.find(kMarker);
        if (pos == std::string::npos) {
            continue;
        }
        std::string extracted = trim_ascii(std::string_view(line).substr(pos + kMarker.size()));
        if (extracted.size() >= 2 &&
            ((extracted.front() == '"' && extracted.back() == '"') ||
             (extracted.front() == '\'' && extracted.back() == '\''))) {
            extracted = trim_ascii(std::string_view(extracted).substr(1, extracted.size() - 2));
        }
        if (extracted.empty()) {
            continue;
        }
        std::filesystem::path p = utf8_to_path(extracted);
        if (iends_with_ascii(path_to_utf8(p.filename()), ".exe")) {
            p = p.parent_path();
        }
        return p;
    }
    return std::nullopt;
}

DiagnosticPaths discover_default_paths() {
    DiagnosticPaths paths;

    // 1. Majestic RP Multiplayer base directory: %AppData%\majestic-launcher\Multiplayer
    if (const auto appdata = get_known_folder_path_roaming_appdata(); appdata.has_value()) {
        paths.multiplayer_dir = *appdata / L"majestic-launcher" / L"Multiplayer";
    }

    // 2. GTA V settings.xml: %USERPROFILE%\Documents\Rockstar Games\GTA V\settings.xml
    if (const auto docs = get_known_folder_path_documents(); docs.has_value()) {
        paths.settings_xml = *docs / L"Rockstar Games" / L"GTA V" / L"settings.xml";
    } else if (const auto profile = get_known_folder_path_profile(); profile.has_value()) {
        paths.settings_xml = *profile / L"Documents" / L"Rockstar Games" / L"GTA V" / L"settings.xml";
    }

    // 3. GTA V Legacy discovery via Registry (Rockstar / Steam / Epic) + fallback to client_*.log
    struct RegCandidate {
        HKEY root;
        const wchar_t* subkey;
        const wchar_t* value;
        const char* source;
    };
    const RegCandidate kRegCandidates[] = {
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Rockstar Games\\Grand Theft Auto V", L"InstallFolder", "Registry (Rockstar)"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Rockstar Games\\Grand Theft Auto V", L"InstallFolder", "Registry (Rockstar)"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Rockstar Games\\GTAV", L"InstallFolderSteam", "Registry (Steam/Rockstar)"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Rockstar Games\\GTAV", L"InstallFolderEpic", "Registry (Epic/Rockstar)"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 271590", L"InstallLocation", "Registry (Steam)"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 271590", L"InstallLocation", "Registry (Steam)"},
    };

    std::filesystem::path fallback_non_legacy;
    std::string fallback_non_legacy_source;

    for (const auto& cand : kRegCandidates) {
        const auto val = read_registry_string(cand.root, cand.subkey, cand.value);
        if (!val.has_value()) {
            continue;
        }
        std::filesystem::path dir(*val);
        if (is_legacy_gta_dir(dir)) {
            paths.gta_dir = std::move(dir);
            paths.gta_discovery_source = cand.source;
            break;
        }
        if (fallback_non_legacy.empty() && looks_like_gta_dir(dir)) {
            fallback_non_legacy = std::move(dir);
            fallback_non_legacy_source = cand.source;
        }
    }

    // Steam libraryfolders.vdf search if still not found
    if (paths.gta_dir.empty()) {
        std::optional<std::wstring> steam_path =
            read_registry_string(HKEY_CURRENT_USER, L"SOFTWARE\\Valve\\Steam", L"SteamPath");
        if (!steam_path.has_value()) {
            steam_path = read_registry_string(
                HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
        }
        if (steam_path.has_value()) {
            if (const auto found = discover_gta_via_steam_libraries(std::filesystem::path(*steam_path));
                found.has_value()) {
                paths.gta_dir = *found;
                paths.gta_discovery_source = "Registry (Steam Library)";
            }
        }
    }

    // Epic Games manifests search if still not found
    if (paths.gta_dir.empty()) {
        if (const auto found = discover_gta_via_epic_manifests(); found.has_value()) {
            paths.gta_dir = *found;
            paths.gta_discovery_source = "Epic Games Manifest";
        }
    }

    // Fallback: parse "Game path:" from latest Multiplayer\logs\client_*.log
    if (paths.gta_dir.empty() && !paths.multiplayer_dir.empty()) {
        if (const auto from_log = extract_game_path_from_client_logs(paths.multiplayer_dir / L"logs");
            from_log.has_value()) {
            paths.gta_dir = *from_log;
            paths.gta_discovery_source = "client_*.log fallback";
        }
    }

    if (paths.gta_dir.empty() && !fallback_non_legacy.empty()) {
        paths.gta_dir = std::move(fallback_non_legacy);
        paths.gta_discovery_source = std::move(fallback_non_legacy_source);
    }

    return paths;
}

} // namespace md
