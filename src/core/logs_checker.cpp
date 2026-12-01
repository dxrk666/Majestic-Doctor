#include "core/logs_checker.hpp"
#include "core/path_discovery.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <set>
#include <sstream>
#include <vector>

namespace md {

namespace {

bool is_hex_addr_token(std::string_view tok) noexcept {
    if (tok.size() < 3) {
        return false;
    }
    if (tok[0] != '0' || (tok[1] != 'x' && tok[1] != 'X')) {
        return false;
    }
    for (std::size_t i = 2; i < tok.size(); ++i) {
        const char c = tok[i];
        const bool is_hex = (c >= '0' && c <= '9') ||
                            (c >= 'a' && c <= 'f') ||
                            (c >= 'A' && c <= 'F');
        if (!is_hex) {
            return false;
        }
    }
    return true;
}

std::string clip_line(std::string_view line, std::size_t max_len = 220) {
    const std::string t = trim_ascii(line);
    if (t.size() <= max_len) {
        return t;
    }
    return t.substr(0, max_len) + "...";
}

std::string join_unique(const std::vector<std::string>& items, std::size_t max_items = 6) {
    std::string out;
    std::set<std::string> seen;
    std::size_t count = 0;
    for (const auto& item : items) {
        if (item.empty() || !seen.insert(item).second) {
            continue;
        }
        if (count >= max_items) {
            out += "\n...";
            break;
        }
        if (!out.empty()) {
            out += "\n";
        }
        out += item;
        ++count;
    }
    return out;
}

bool is_ascii_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

bool is_hex_digit(char c) noexcept {
    return is_ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Validates canonical UUID format: 8-4-4-4-12 hex digits (36 chars total).
bool is_uuid_string(std::string_view s) noexcept {
    if (s.size() != 36) {
        return false;
    }
    for (std::size_t i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != '-') {
                return false;
            }
        } else if (!is_hex_digit(s[i])) {
            return false;
        }
    }
    return true;
}

std::string format_file_mtime_local(const std::filesystem::path& p) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad) == 0) {
        return {};
    }
    FILETIME local_ft{};
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&fad.ftLastWriteTime, &local_ft) == 0 ||
        FileTimeToSystemTime(&local_ft, &st) == 0) {
        return {};
    }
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

struct ReShadeHeaderInfo {
    std::string version; // Strictly X.Y.Z or X.Y.Z.W if found; empty otherwise
    bool is_64bit = false;
    bool has_full_addon_support = false;
};

// Parses numeric version token X.Y.Z or X.Y.Z.W starting strictly AFTER "ReShade version".
std::string parse_version_after_marker(std::string_view tail) {
    const std::size_t n = tail.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (!is_ascii_digit(tail[i])) {
            continue;
        }
        // Must start a token (preceded by whitespace, quote, ':', 'v', or start)
        if (i > 0) {
            const char prev = tail[i - 1];
            const bool valid_prev = (prev == ' ' || prev == '\t' || prev == '\'' || prev == '"' ||
                                     prev == ':' || prev == 'v' || prev == 'V' || prev == '(');
            if (!valid_prev) {
                continue;
            }
        }
        std::size_t p = i;
        int parts = 0;
        bool valid = true;
        while (p < n && parts < 4) {
            const std::size_t dstart = p;
            while (p < n && is_ascii_digit(tail[p])) {
                ++p;
            }
            if (p == dstart || (p - dstart) > 6) {
                valid = false;
                break;
            }
            ++parts;
            if (p < n && tail[p] == '.') {
                if (parts == 4) {
                    break;
                }
                ++p;
            } else {
                break;
            }
        }
        if (valid && (parts == 3 || parts == 4)) {
            return std::string(tail.substr(i, p - i));
        }
    }
    return {};
}

ReShadeHeaderInfo extract_reshade_header_info(std::string_view content) {
    ReShadeHeaderInfo info;
    constexpr std::string_view kMarker = "reshade version";

    std::size_t checked_lines = 0;
    for (const auto& line : split_lines(content)) {
        if (info.version.empty()) {
            const std::string lower = to_lower_ascii(line);
            const std::size_t pos = lower.find(kMarker);
            if (pos != std::string::npos) {
                const std::string_view tail = std::string_view(line).substr(pos + kMarker.size());
                info.version = parse_version_after_marker(tail);
                if (icontains_ascii(tail, "64-bit") || icontains_ascii(tail, "x64")) {
                    info.is_64bit = true;
                }
                if (icontains_ascii(line, "with full add-on support") &&
                    !icontains_ascii(line, "without full add-on support")) {
                    info.has_full_addon_support = true;
                }
            }
        }
        if (checked_lines < 25) {
            if (icontains_ascii(line, "with full add-on support") &&
                !icontains_ascii(line, "without full add-on support")) {
                info.has_full_addon_support = true;
            }
            if (!info.version.empty() && !info.is_64bit && icontains_ascii(line, "64-bit")) {
                info.is_64bit = true;
            }
        }
        ++checked_lines;
        if (!info.version.empty() && checked_lines >= 25) {
            break;
        }
    }
    return info;
}

bool is_benign_g9ec_skip_line(std::string_view line) noexcept {
    return icontains_ascii(line, "skipping game dlc:") ||
           icontains_ascii(line, "(not whitelisted)");
}

bool is_real_g9ec_error_line(std::string_view line) noexcept {
    return icontains_ascii(line, "error") ||
           icontains_ascii(line, "failed") ||
           icontains_ascii(line, "crash") ||
           icontains_ascii(line, "corrupt") ||
           icontains_ascii(line, "missing") ||
           icontains_ascii(line, "fatal") ||
           icontains_ascii(line, "exception") ||
           icontains_ascii(line, "cannot load") ||
           icontains_ascii(line, "invalid");
}

bool is_benign_cef_noise_line(std::string_view line) noexcept {
    return icontains_ascii(line, "external_registry_loader_win.cc") ||
           icontains_ascii(line, "software\\google\\chrome\\extensions") ||
           icontains_ascii(line, "software/google/chrome/extensions");
}

bool is_real_cef_gpu_error_line(std::string_view line) noexcept {
    if (is_benign_cef_noise_line(line)) {
        return false;
    }
    return icontains_ascii(line, "gpu_process") ||
           icontains_ascii(line, "gl_surface") ||
           icontains_ascii(line, "angle") ||
           icontains_ascii(line, "d3d") ||
           icontains_ascii(line, "dxgi") ||
           icontains_ascii(line, "context lost") ||
           icontains_ascii(line, "sharedimage") ||
           icontains_ascii(line, "viz/") ||
           icontains_ascii(line, "viz\\") ||
           icontains_ascii(line, "viz:") ||
           icontains_ascii(line, "viz_") ||
           icontains_ascii(line, " viz ") ||
           icontains_ascii(line, "fatal") ||
           icontains_ascii(line, "crash") ||
           icontains_ascii(line, "out of memory");
}

struct SignatureHits {
    std::vector<std::string> err_gfx_d3d_init;
    std::vector<std::string> err_mem_alloc;
    std::vector<std::string> access_violation;
    std::vector<std::string> dxgi_device_removed;
    std::vector<std::string> failed_inject_dll;
    std::vector<std::string> rpf_version_differs;
    std::vector<std::string> gen9_g9ec;
    std::vector<std::string> invalid_vehicle_wheel;
    std::vector<std::string> patcher_errors;
    std::vector<std::string> service_errors;
    std::vector<std::string> cef_gpu_errors;
};

void scan_log_lines_for_signatures(
    const std::string& source_name,
    std::string_view content,
    SignatureHits& hits,
    bool has_enhanced_exe = false,
    bool is_patcher_log = false,
    bool is_service_log = false,
    bool is_cef_log = false) {
    for (const auto& raw_line : split_lines(content)) {
        const std::string line = trim_ascii(raw_line);
        if (line.empty()) {
            continue;
        }
        if (is_cef_log && is_benign_cef_noise_line(line)) {
            continue;
        }
        const std::string tagged = "[" + source_name + "] " + clip_line(line);

        if (icontains_ascii(line, "ERR_GFX_D3D_INIT")) {
            hits.err_gfx_d3d_init.push_back(tagged);
        }
        if (icontains_ascii(line, "ERR_MEM_EMBEDDEDALLOC_ALLOC")) {
            hits.err_mem_alloc.push_back(tagged);
        }
        if (icontains_ascii(line, "0xc0000005") || icontains_ascii(line, "c0000005")) {
            hits.access_violation.push_back(tagged);
        }
        if (icontains_ascii(line, "DXGI_ERROR_DEVICE_REMOVED") ||
            icontains_ascii(line, "DXGI_ERROR_DEVICE_HUNG") ||
            icontains_ascii(line, "DEVICE_HUNG")) {
            hits.dxgi_device_removed.push_back(tagged);
        }
        if (icontains_ascii(line, "MAJESTIC: Failed to inject DLL") ||
            icontains_ascii(line, "Failed to inject DLL")) {
            hits.failed_inject_dll.push_back(tagged);
        }
        if (icontains_ascii(line, "rpf version") && icontains_ascii(line, "differs")) {
            hits.rpf_version_differs.push_back(tagged);
        }
        if (icontains_ascii(line, "_g9ec") && !is_benign_g9ec_skip_line(line)) {
            if (has_enhanced_exe || is_real_g9ec_error_line(line)) {
                hits.gen9_g9ec.push_back(tagged);
            }
        }
        if (icontains_ascii(line, "Invalid vehicle wheel drawable index")) {
            hits.invalid_vehicle_wheel.push_back(tagged);
        }

        if (is_patcher_log &&
            (icontains_ascii(line, "error") || icontains_ascii(line, "failed") ||
             icontains_ascii(line, "exception") || icontains_ascii(line, "corrupt") ||
             icontains_ascii(line, "access denied"))) {
            hits.patcher_errors.push_back(tagged);
        }
        if (is_service_log &&
            (icontains_ascii(line, "error") || icontains_ascii(line, "failed") ||
             icontains_ascii(line, "denied"))) {
            hits.service_errors.push_back(tagged);
        }
        if (is_cef_log) {
            if (is_real_cef_gpu_error_line(line)) {
                hits.cef_gpu_errors.push_back(tagged);
            }
        } else if (icontains_ascii(line, "cef") && is_real_cef_gpu_error_line(line)) {
            hits.cef_gpu_errors.push_back(tagged);
        }
    }
}

void analyze_reshade_log(
    const std::string& location_label,
    const std::filesystem::path& log_path,
    LogsCheckResult& out) {
    const auto read_res = read_text_file_bounded(log_path, 4u * 1024u * 1024u, true);
    if (!read_res.ok) {
        return;
    }

    const ReShadeHeaderInfo hdr = extract_reshade_header_info(read_res.content);
    if (!hdr.version.empty()) {
        std::string meta_ru;
        std::string meta_en;
        if (hdr.is_64bit) {
            meta_ru += "64-bit";
            meta_en += "64-bit";
        }
        if (hdr.has_full_addon_support) {
            if (!meta_ru.empty()) {
                meta_ru += ", ";
                meta_en += ", ";
            }
            meta_ru += "полная поддержка аддонов (Full Add-on Support)";
            meta_en += "with full add-on support";
        }

        std::string summary_ver = hdr.version;
        if (!meta_en.empty()) {
            summary_ver += " (" + meta_en + ")";
        }
        out.summary.reshade_versions.push_back("[" + location_label + "] " + summary_ver);

        std::string det_ru = "Версия ReShade: " + hdr.version;
        std::string det_en = "ReShade version: " + hdr.version;
        if (!meta_ru.empty()) {
            det_ru += " (" + meta_ru + ")";
            det_en += " (" + meta_en + ")";
        }
        det_ru += "\nФайл: " + path_to_utf8(log_path);
        det_en += "\nFile: " + path_to_utf8(log_path);

        out.findings.push_back(Finding{
            "LOG_RESHADE_VERSION",
            Category::Logs,
            Severity::Info,
            {"Обнаружен ReShade.log (" + location_label + "): v" + hdr.version,
             "ReShade.log found (" + location_label + "): v" + hdr.version},
            {det_ru, det_en},
            {"Для Majestic Upscaler требуется ReShade 6.x с полной поддержкой аддонов (Full Add-on Support).",
             "Majestic Upscaler requires ReShade 6.x with Full Add-on Support."}
        });
    } else if (!trim_ascii(read_res.content).empty()) {
        out.summary.reshade_versions.push_back("[" + location_label + "] unknown");
        out.findings.push_back(Finding{
            "LOG_RESHADE_VERSION",
            Category::Logs,
            Severity::Info,
            {"Обнаружен ReShade.log (" + location_label + "): версия не определена",
             "ReShade.log found (" + location_label + "): version unknown"},
            {"Версия ReShade: не определена\nФайл: " + path_to_utf8(log_path),
             "ReShade version: unknown\nFile: " + path_to_utf8(log_path)},
            {"Убедитесь, что используется актуальная сборка ReShade 6.x с полной поддержкой аддонов (Full Add-on Support).",
             "Ensure you are running an up-to-date ReShade 6.x build with Full Add-on Support."}
        });
    }

    std::vector<std::string> addons_disabled_lines;
    std::vector<std::string> addon_load_errors;
    std::vector<std::string> postfx_lines;
    std::vector<std::string> msaa_lines;
    std::vector<std::string> upscaler_error_lines;
    std::vector<std::string> upscaler_info_lines;

    for (const auto& raw_line : split_lines(read_res.content)) {
        const std::string line = trim_ascii(raw_line);
        if (line.empty()) {
            continue;
        }
        const std::string clipped = "[" + location_label + "] " + clip_line(line);

        // Check disabled add-on support / standard ReShade build blocking add-ons
        if (icontains_ascii(line, "add-ons are disabled") ||
            icontains_ascii(line, "add-ons have been disabled") ||
            icontains_ascii(line, "without add-on support") ||
            icontains_ascii(line, "without full add-on support") ||
            icontains_ascii(line, "loading add-ons is disabled") ||
            icontains_ascii(line, "add-on support is disabled") ||
            icontains_ascii(line, "high network activity discovered") ||
            (icontains_ascii(line, "network activity") &&
             (icontains_ascii(line, "add-on") || icontains_ascii(line, "disabled")))) {
            addons_disabled_lines.push_back(clipped);
        }

        // Check .addon64 loading failures
        if (icontains_ascii(line, ".addon64") &&
            (icontains_ascii(line, "failed") || icontains_ascii(line, "error") ||
             icontains_ascii(line, "could not") || icontains_ascii(line, "unable") ||
             icontains_ascii(line, "skipped") || icontains_ascii(line, "incompatible") ||
             icontains_ascii(line, "not loaded"))) {
            addon_load_errors.push_back(clipped);
        }

        // Check postfx.fxc mentions
        if (icontains_ascii(line, "postfx.fxc")) {
            postfx_lines.push_back(clipped);
        }

        // Check MSAA messages
        if (icontains_ascii(line, "msaa") &&
            (icontains_ascii(line, "warn") || icontains_ascii(line, "error") ||
             icontains_ascii(line, "disable") || icontains_ascii(line, "unsupported") ||
             icontains_ascii(line, "enabled") || icontains_ascii(line, "detected") ||
             icontains_ascii(line, "incompatible"))) {
            msaa_lines.push_back(clipped);
        }

        // Check DLSS / FSR messages
        if (icontains_ascii(line, "dlss") || icontains_ascii(line, "fsr")) {
            if (icontains_ascii(line, "error") || icontains_ascii(line, "failed") ||
                icontains_ascii(line, "missing") || icontains_ascii(line, "not found") ||
                icontains_ascii(line, "unavailable") || icontains_ascii(line, "cannot")) {
                upscaler_error_lines.push_back(clipped);
            } else {
                upscaler_info_lines.push_back(clipped);
            }
        }
    }

    if (!addons_disabled_lines.empty()) {
        out.findings.push_back(Finding{
            "LOG_RESHADE_ADDONS_DISABLED",
            Category::Logs,
            Severity::Error,
            {"ReShade установлен БЕЗ полной поддержки аддонов (аддоны заблокированы)",
             "ReShade add-ons are disabled/blocked (missing Full Add-on Support)"},
            {"В ReShade.log обнаружены сообщения о блокировке аддонов:\n" + join_unique(addons_disabled_lines),
             "ReShade.log reports add-ons are disabled or blocked:\n" + join_unique(addons_disabled_lines)},
            {"1. Скачайте официальный установщик ReShade именно версии «with full add-on support».\n"
             "2. Замените dxgi.dll на версию с поддержкой аддонов (обычная сборка ReShade блокирует .addon64 в мультиплеере).",
             "1. Download the official ReShade installer labeled 'with full add-on support'.\n"
             "2. Replace dxgi.dll with the full add-on build (standard ReShade disables .addon64 in multiplayer)."}
        });
    }

    if (!addon_load_errors.empty()) {
        out.findings.push_back(Finding{
            "LOG_RESHADE_ADDON_LOAD_ERROR",
            Category::Logs,
            Severity::Error,
            {"Ошибки загрузки .addon64 в ReShade.log", "Failed to load .addon64 in ReShade.log"},
            {"Обнаружены сбои загрузки аддонов:\n" + join_unique(addon_load_errors),
             "Add-on load errors detected:\n" + join_unique(addon_load_errors)},
            {"1. Убедитесь, что установлен Visual C++ Redistributable 2015-2022 (x64).\n"
             "2. Проверьте, что версия ReShade совместима с аддоном и файл .addon64 не заблокирован антивирусом.",
             "1. Install Microsoft Visual C++ Redistributable 2015-2022 (x64).\n"
             "2. Ensure your ReShade version matches the add-on ABI and antivirus hasn't quarantined it."}
        });
    }

    if (!postfx_lines.empty()) {
        bool has_err = false;
        for (const auto& l : postfx_lines) {
            if (icontains_ascii(l, "error") || icontains_ascii(l, "fail") || icontains_ascii(l, "warn")) {
                has_err = true;
                break;
            }
        }
        out.findings.push_back(Finding{
            "LOG_RESHADE_POSTFX_FXC",
            Category::Logs,
            has_err ? Severity::Warning : Severity::Info,
            {"Упоминания postfx.fxc в ReShade.log (" + location_label + ")",
             "postfx.fxc messages in ReShade.log (" + location_label + ")"},
            {"Найденные строки:\n" + join_unique(postfx_lines),
             "Matching lines:\n" + join_unique(postfx_lines)},
            {"Если Majestic Upscaler не находит шейдер postfx.fxc — убедитесь, что вы используете GTA V Legacy (DirectX 11) и отключили конфликтующие моды пост-обработки.",
             "If Majestic Upscaler reports postfx.fxc issues, verify GTA V Legacy (DirectX 11) is active and remove conflicting post-FX mods."}
        });
    }

    if (!msaa_lines.empty()) {
        out.findings.push_back(Finding{
            "LOG_RESHADE_MSAA",
            Category::Logs,
            Severity::Warning,
            {"Предупреждение про MSAA в ReShade.log (" + location_label + ")",
             "MSAA warning in ReShade.log (" + location_label + ")"},
            {"Найденные строки:\n" + join_unique(msaa_lines),
             "Matching lines:\n" + join_unique(msaa_lines)},
            {"Отключите MSAA в настройках графики GTA V (<MSAA value=\"0\" />).",
             "Disable MSAA in GTA V Graphics Settings (<MSAA value=\"0\" />)."}
        });
    }

    if (!upscaler_error_lines.empty()) {
        out.findings.push_back(Finding{
            "LOG_RESHADE_UPSCALER_ERROR",
            Category::Logs,
            Severity::Warning,
            {"Ошибки DLSS / FSR в ReShade.log (" + location_label + ")",
             "DLSS / FSR errors in ReShade.log (" + location_label + ")"},
            {"Обнаружены ошибки инициализации апскейлера:\n" + join_unique(upscaler_error_lines),
             "Upscaler initialization errors found:\n" + join_unique(upscaler_error_lines)},
            {"1. Проверьте наличие DLSS\\nvngx_dlss.dll и FSR\\amd_fidelityfx_dx12.dll рядом с Majestic_Upscaler.addon64.\n"
             "2. Обновите драйвер видеокарты и убедитесь, что MSAA выключен и выбран DirectX 11.",
             "1. Verify DLSS\\nvngx_dlss.dll and FSR\\amd_fidelityfx_dx12.dll exist next to Majestic_Upscaler.addon64.\n"
             "2. Update your GPU driver, ensure MSAA is Off, and verify DirectX 11 is enabled."}
        });
    } else if (!upscaler_info_lines.empty()) {
        out.findings.push_back(Finding{
            "LOG_RESHADE_UPSCALER_INFO",
            Category::Logs,
            Severity::Info,
            {"Статус DLSS / FSR из ReShade.log (" + location_label + ")",
             "DLSS / FSR status from ReShade.log (" + location_label + ")"},
            {"Найденные строки:\n" + join_unique(upscaler_info_lines, 4),
             "Matching lines:\n" + join_unique(upscaler_info_lines, 4)},
            {"Действий не требуется.", "No action required."}
        });
    }
}

void scan_crashdumps_directory(const std::filesystem::path& crashdumps_dir, LogsCheckResult& out) {
    std::error_code ec;
    if (crashdumps_dir.empty() || !std::filesystem::exists(crashdumps_dir, ec) || ec ||
        !std::filesystem::is_directory(crashdumps_dir, ec) || ec) {
        return;
    }

    // STRICT READ-ONLY METADATA ONLY: never open or read binary .dmp / .zip contents!
    std::vector<CrashDumpRecord> parsed_dumps;
    for (const auto& entry : std::filesystem::directory_iterator(crashdumps_dir, ec)) {
        if (ec) {
            break;
        }
        std::error_code entry_ec;
        if (!entry.is_regular_file(entry_ec) || entry_ec) {
            continue;
        }
        const std::string fname = path_to_utf8(entry.path().filename());
        if (!iends_with_ascii(fname, ".dmp")) {
            continue;
        }
        ++out.summary.crashdumps.total_dmp_count;

        CrashDumpRecord rec;
        if (const auto parsed = parse_crashdump_filename(fname); parsed.has_value()) {
            rec = *parsed;
        } else {
            rec.filename = fname;
        }

        std::error_code time_ec;
        const auto mtime = entry.last_write_time(time_ec);
        if (!time_ec) {
            rec.sort_key = static_cast<std::int64_t>(mtime.time_since_epoch().count());
        }
        parsed_dumps.push_back(std::move(rec));
    }

    if (out.summary.crashdumps.total_dmp_count == 0) {
        out.findings.push_back(Finding{
            "LOG_CRASHDUMPS_NONE",
            Category::Logs,
            Severity::Ok,
            {"Крашдампы (.dmp) не обнаружены", "No crashdumps (.dmp) found"},
            {"В папке Multiplayer\\crashdumps нет файлов .dmp.",
             "No .dmp files found in Multiplayer\\crashdumps."},
            {"Действий не требуется.", "No action required."}
        });
        return;
    }

    if (!parsed_dumps.empty()) {
        const auto latest_it = std::max_element(
            parsed_dumps.begin(),
            parsed_dumps.end(),
            [](const CrashDumpRecord& a, const CrashDumpRecord& b) {
                if (a.sort_key != b.sort_key) {
                    return a.sort_key < b.sort_key;
                }
                if (a.timestamp != b.timestamp) {
                    return a.timestamp < b.timestamp;
                }
                return a.filename < b.filename;
            });
        out.summary.crashdumps.latest = *latest_it;
    }

    std::string det_ru = "Найдено файлов .dmp: " + std::to_string(out.summary.crashdumps.total_dmp_count) + ".";
    std::string det_en = "Found .dmp files: " + std::to_string(out.summary.crashdumps.total_dmp_count) + ".";
    if (out.summary.crashdumps.latest.has_value()) {
        const auto& l = *out.summary.crashdumps.latest;
        det_ru += "\nПоследний крашдамп: " + l.filename;
        det_en += "\nLatest crashdump: " + l.filename;
        if (!l.timestamp.empty()) {
            det_ru += "\nДата/время: " + l.timestamp;
            det_en += "\nDate/time: " + l.timestamp;
        }
        if (!l.platform.empty()) {
            det_ru += " | Платформа: " + l.platform;
            det_en += " | Platform: " + l.platform;
        }
        if (!l.version.empty()) {
            det_ru += " | Версия: " + l.version;
            det_en += " | Version: " + l.version;
        }
        if (!l.hex_address.empty()) {
            det_ru += " | Адрес: " + l.hex_address;
            det_en += " | Address: " + l.hex_address;
        }
    }

    const Severity sev = (out.summary.crashdumps.total_dmp_count >= 5) ? Severity::Warning : Severity::Info;
    out.findings.push_back(Finding{
        "LOG_CRASHDUMPS_SUMMARY",
        Category::Logs,
        sev,
        {"Найдены крашдампы Majestic RP: " + std::to_string(out.summary.crashdumps.total_dmp_count) + " шт.",
         "Majestic RP crashdumps detected: " + std::to_string(out.summary.crashdumps.total_dmp_count)},
        {det_ru, det_en},
        {"При обращении в техподдержку приложите этот отчёт диагностики и последний файл .dmp из папки Multiplayer\\crashdumps.",
         "When contacting support, attach this diagnostic report along with the latest .dmp from Multiplayer\\crashdumps."}
    });
}

} // namespace

std::optional<CrashDumpRecord> parse_crashdump_filename(std::string_view filename) {
    if (!iends_with_ascii(filename, ".dmp")) {
        return std::nullopt;
    }
    const std::string_view stem = filename.substr(0, filename.size() - 4);

    std::vector<std::string_view> tokens;
    std::size_t start = 0;
    while (start <= stem.size()) {
        const std::size_t us = stem.find('_', start);
        if (us == std::string_view::npos) {
            tokens.push_back(stem.substr(start));
            break;
        }
        tokens.push_back(stem.substr(start, us - start));
        start = us + 1;
    }

    // Expected: majestic_<branch>_<ver>_<platform>_<0xAddr>_<timestamp...>
    if (tokens.size() < 6 || !iequals_ascii(tokens[0], "majestic")) {
        return std::nullopt;
    }

    std::size_t addr_idx = std::string_view::npos;
    for (std::size_t i = 4; i < tokens.size(); ++i) {
        if (is_hex_addr_token(tokens[i])) {
            addr_idx = i;
            break;
        }
    }
    if (addr_idx == std::string_view::npos || addr_idx < 4 || addr_idx + 1 >= tokens.size()) {
        return std::nullopt;
    }

    CrashDumpRecord rec;
    rec.filename = std::string(filename);
    rec.hex_address = std::string(tokens[addr_idx]);
    rec.platform = std::string(tokens[addr_idx - 1]);
    rec.version = std::string(tokens[addr_idx - 2]);

    std::string branch;
    for (std::size_t i = 1; i + 2 < addr_idx; ++i) {
        if (!branch.empty()) {
            branch.push_back('_');
        }
        branch.append(tokens[i]);
    }
    rec.branch = std::move(branch);

    std::string ts;
    for (std::size_t i = addr_idx + 1; i < tokens.size(); ++i) {
        if (!ts.empty()) {
            ts.push_back('_');
        }
        ts.append(tokens[i]);
    }
    rec.timestamp = std::move(ts);
    return rec;
}

LogsCheckResult run_logs_checks(const DiagnosticPaths& paths) {
    LogsCheckResult out;

    // 1. Analyze ReShade.log in BOTH locations
    if (!paths.multiplayer_dir.empty()) {
        analyze_reshade_log("mods\\graphics", paths.multiplayer_dir / L"mods" / L"graphics" / L"ReShade.log", out);
    }
    if (!paths.gta_dir.empty()) {
        analyze_reshade_log("GTA V root", paths.gta_dir / L"ReShade.log", out);
    }

    // 2. Analyze Multiplayer\logs\ files
    if (!paths.multiplayer_dir.empty()) {
        const auto logs_dir = paths.multiplayer_dir / L"logs";
        SignatureHits hits;

        std::error_code enh_ec;
        const bool has_enhanced_exe = !paths.gta_dir.empty() &&
            std::filesystem::exists(paths.gta_dir / L"GTA5_Enhanced.exe", enh_ec) && !enh_ec;

        // latest_crashdump.log (read completely up to 2 MB)
        {
            const auto p = logs_dir / L"latest_crashdump.log";
            const auto r = read_text_file_bounded(p, 2u * 1024u * 1024u, false);
            if (r.ok) {
                const std::string trimmed = trim_ascii(r.content);
                if (!trimmed.empty()) {
                    const std::string mtime_str = format_file_mtime_local(p);
                    if (is_uuid_string(trimmed)) {
                        out.summary.latest_crashdump_excerpt = trimmed;
                        std::string det_ru = "ID краш-репорта: " + trimmed;
                        std::string det_en = "Crash report ID: " + trimmed;
                        if (!mtime_str.empty()) {
                            det_ru += "\nДата изменения файла: " + mtime_str;
                            det_en += "\nFile last modified: " + mtime_str;
                        }
                        det_ru += "\nФайл содержит только UUID последнего краш-репорта (без стека/описания ошибки).";
                        det_en += "\nThis file contains only the latest crash report UUID (no stack trace or error details).";
                        out.findings.push_back(Finding{
                            "LOG_LATEST_CRASHDUMP_SUMMARY",
                            Category::Logs,
                            Severity::Info,
                            {"ID последнего краш-репорта (latest_crashdump.log)",
                             "Latest crash report ID (latest_crashdump.log)"},
                            {det_ru, det_en},
                            {"Этот ID можно приложить при обращении в техподдержку Majestic RP, чтобы разработчики нашли ваш краш-репорт.",
                             "Provide this ID when contacting Majestic RP support so developers can locate your crash report."}
                        });
                    } else {
                        scan_log_lines_for_signatures("latest_crashdump.log", r.content, hits, has_enhanced_exe);
                        std::vector<std::string> preview;
                        for (const auto& l : split_lines(r.content)) {
                            const std::string t = trim_ascii(l);
                            if (!t.empty()) {
                                preview.push_back(clip_line(t, 180));
                            }
                            if (preview.size() >= 12) {
                                break;
                            }
                        }
                        out.summary.latest_crashdump_excerpt = join_unique(preview, 12);
                        std::string det_ru;
                        std::string det_en;
                        if (!mtime_str.empty()) {
                            det_ru += "Дата изменения файла: " + mtime_str + "\n";
                            det_en += "File last modified: " + mtime_str + "\n";
                        }
                        det_ru += "Фрагмент latest_crashdump.log:\n" + out.summary.latest_crashdump_excerpt;
                        det_en += "Excerpt from latest_crashdump.log:\n" + out.summary.latest_crashdump_excerpt;
                        out.findings.push_back(Finding{
                            "LOG_LATEST_CRASHDUMP_SUMMARY",
                            Category::Logs,
                            Severity::Warning,
                            {"Сводка последнего краша (latest_crashdump.log)",
                             "Latest crash summary (latest_crashdump.log)"},
                            {det_ru, det_en},
                            {"Проверьте конкретные сигнатуры ошибок ниже. Если причина неясна, скопируйте отчёт и отправьте в техподдержку Majestic RP.",
                             "Review the specific crash signatures below. If unclear, copy this sanitized report and share it with Majestic RP support."}
                        });
                    }
                }
            }
        }

        // majestic-patcher.log
        {
            const auto p = logs_dir / L"majestic-patcher.log";
            const auto r = read_text_file_bounded(p, 2u * 1024u * 1024u, true);
            if (r.ok) {
                scan_log_lines_for_signatures("majestic-patcher.log", r.content, hits, has_enhanced_exe, true, false, false);
            }
        }

        // cef.log (only if file size > 0 bytes; report ONLY real CEF GPU/render/process errors)
        {
            const auto p = logs_dir / L"cef.log";
            const auto r = read_text_file_bounded(p, 2u * 1024u * 1024u, true);
            if (r.ok && r.file_size > 0 && !trim_ascii(r.content).empty()) {
                scan_log_lines_for_signatures("cef.log", r.content, hits, has_enhanced_exe, false, false, true);
                if (!hits.cef_gpu_errors.empty()) {
                    out.summary.cef_log_excerpt = join_unique(hits.cef_gpu_errors, 6);
                }
            }
        }

        // Latest client_YYYY-MM-DD_HH-MM-SS.log
        if (const auto latest_client = find_latest_log_file(logs_dir, "client_", ".log");
            latest_client.has_value()) {
            out.summary.latest_client_log_name = path_to_utf8(latest_client->filename());
            const auto r = read_text_file_bounded(*latest_client, 4u * 1024u * 1024u, true);
            if (r.ok) {
                scan_log_lines_for_signatures(out.summary.latest_client_log_name, r.content, hits, has_enhanced_exe);
            }
        }

        // Latest service_YYYY-MM-DD_HH-MM-SS.log
        if (const auto latest_service = find_latest_log_file(logs_dir, "service_", ".log");
            latest_service.has_value()) {
            out.summary.latest_service_log_name = path_to_utf8(latest_service->filename());
            const auto r = read_text_file_bounded(*latest_service, 4u * 1024u * 1024u, true);
            if (r.ok) {
                scan_log_lines_for_signatures(out.summary.latest_service_log_name, r.content, hits, has_enhanced_exe, false, true, false);
            }
        }

        // Emit findings for detected signatures
        bool any_crash_sig = false;

        if (!hits.err_gfx_d3d_init.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_ERR_GFX_D3D_INIT",
                Category::Logs,
                Severity::Error,
                {"Обнаружена ошибка ERR_GFX_D3D_INIT", "ERR_GFX_D3D_INIT error detected"},
                {"Сбой инициализации/рендера DirectX:\n" + join_unique(hits.err_gfx_d3d_init),
                 "DirectX initialization/rendering crash detected:\n" + join_unique(hits.err_gfx_d3d_init)},
                {"1. Убедитесь, что в settings.xml задано DX_Version = 2 (DirectX 11) и MSAA = 0.\n"
                 "2. Уберите конфликтные оверлеи (RTSS, MSI Afterburner, Overwolf) и дубликаты dxgi.dll / d3d11.dll.\n"
                 "3. Сбросьте разгон видеокарты (GPU/VRAM) и выполните чистую переустановку драйвера GPU.",
                 "1. Ensure DX_Version = 2 (DirectX 11) and MSAA = 0 in settings.xml.\n"
                 "2. Close conflicting overlays (RTSS, MSI Afterburner, Overwolf) and remove duplicate dxgi.dll / d3d11.dll.\n"
                 "3. Revert GPU/VRAM overclocks and perform a clean GPU driver reinstall."}
            });
        }

        if (!hits.err_mem_alloc.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_ERR_MEM_ALLOC",
                Category::Logs,
                Severity::Error,
                {"Ошибка нехватки памяти игры (ERR_MEM_EMBEDDEDALLOC_ALLOC)",
                 "Game memory allocation crash (ERR_MEM_EMBEDDEDALLOC_ALLOC)"},
                {"Движку GTA V не хватило выделенной памяти/пулов:\n" + join_unique(hits.err_mem_alloc),
                 "GTA V engine ran out of allocated memory/pools:\n" + join_unique(hits.err_mem_alloc)},
                {"1. Закройте тяжёлые фоновые приложения (браузер с десятками вкладок, OBS) перед входом в игру.\n"
                 "2. Проверьте файл подкачки Windows (рекомендуется от 16 ГБ на быстром SSD с достаточным свободным местом).\n"
                 "3. Снизьте качество текстур и уберите тяжёлые графические редуксы/паки.",
                 "1. Close memory-heavy background apps before launching.\n"
                 "2. Ensure Windows Pagefile is enabled (16 GB+ recommended on an SSD with free space).\n"
                 "3. Lower Texture Quality and test without heavy Redux/texture packs."}
            });
        }

        if (!hits.access_violation.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_ACCESS_VIOLATION",
                Category::Logs,
                Severity::Error,
                {"Критическое исключение памяти (0xc0000005 Access Violation)",
                 "Critical memory access violation (0xc0000005)"},
                {"Зафиксирован код исключения 0xc0000005:\n" + join_unique(hits.access_violation),
                 "Exception code 0xc0000005 recorded:\n" + join_unique(hits.access_violation)},
                {"1. Проверьте, нет ли конфликтующих модов/редуксов, ScriptHookV или двойных DLL ReShade.\n"
                 "2. Выполните проверку целостности файлов GTA V Legacy и кэша Majestic Launcher.\n"
                 "3. Если проблема повторяется — временно протестируйте запуск без ReShade/аддонов и с отключёнными оверлеями.",
                 "1. Check for conflicting mods/Redux packs, ScriptHookV, or duplicate ReShade DLLs.\n"
                 "2. Verify integrity of GTA V Legacy files and Majestic Launcher cache.\n"
                 "3. Test launching without ReShade/add-ons and overlays to isolate the faulting module."}
            });
        }

        if (!hits.dxgi_device_removed.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_DXGI_DEVICE_REMOVED",
                Category::Logs,
                Severity::Error,
                {"Сброс видеодрайвера (DXGI_ERROR_DEVICE_REMOVED / DEVICE_HUNG)",
                 "GPU driver reset (DXGI_ERROR_DEVICE_REMOVED / DEVICE_HUNG)"},
                {"Видеокарта перестала отвечать DirectX:\n" + join_unique(hits.dxgi_device_removed),
                 "GPU stopped responding to DirectX:\n" + join_unique(hits.dxgi_device_removed)},
                {"1. Уберите разгон или андервольт видеокарты (включая XMP/EXPO при нестабильности).\n"
                 "2. Обновите или переустановите драйвер видеокарты с помощью DDU.\n"
                 "3. Проверьте температуры GPU и отключите оверлеи (RTSS / Overwolf / Discord).",
                 "1. Remove GPU overclocks/undervolts.\n"
                 "2. Reinstall GPU drivers cleanly using DDU.\n"
                 "3. Check GPU temperatures and disable overlays (RTSS / Overwolf / Discord)."}
            });
        }

        if (!hits.failed_inject_dll.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_FAILED_INJECT_DLL",
                Category::Logs,
                Severity::Error,
                {"Ошибка внедрения клиента (MAJESTIC: Failed to inject DLL)",
                 "Client injection failed (MAJESTIC: Failed to inject DLL)"},
                {"Обнаружен сбой инжекта клиента Majestic:\n" + join_unique(hits.failed_inject_dll),
                 "Majestic client DLL injection failure detected:\n" + join_unique(hits.failed_inject_dll)},
                {"1. Добавьте папки GTA V и Majestic Launcher (включая Multiplayer) в исключения антивируса / Защитника Windows.\n"
                 "2. Закройте античиты других игр (Vanguard/FACEIT) на время игры, если они блокируют инжект.\n"
                 "3. Убедитесь, что в пути нет кириллицы, и перезапустите лаунчер.",
                 "1. Add both GTA V and Majestic Launcher (including Multiplayer) folders to Windows Defender / antivirus exclusions.\n"
                 "2. Check if third-party kernel anti-cheats or security suites are blocking injection.\n"
                 "3. Ensure paths contain no Cyrillic characters and restart the launcher."}
            });
        }

        if (!hits.rpf_version_differs.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_RPF_VERSION_DIFFERS",
                Category::Logs,
                Severity::Error,
                {"Несовпадение версии архивов игры (Rpf version differs)",
                 "Game RPF archive version mismatch (Rpf version differs)"},
                {"Файлы GTA V изменены или не соответствуют ожидаемой версии:\n" + join_unique(hits.rpf_version_differs),
                 "GTA V archives are modified or mismatched:\n" + join_unique(hits.rpf_version_differs)},
                {"1. Выполните проверку целостности файлов GTA V Legacy в Steam / Epic Games / Rockstar Launcher.\n"
                 "2. Удалите устаревший Redux или заменённые .rpf файлы и проверьте кэш Majestic Launcher.",
                 "1. Verify GTA V Legacy game files in Steam / Epic Games / Rockstar Launcher.\n"
                 "2. Remove outdated Redux packs or modified .rpf archives, then verify Majestic Launcher files."}
            });
        }

        if (!hits.gen9_g9ec.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_GEN9_G9EC",
                Category::Logs,
                Severity::Error,
                {"Обнаружены следы GTA V Enhanced / Gen9 (_g9ec)",
                 "GTA V Enhanced / Gen9 leftovers detected (_g9ec)"},
                {"В логах упоминаются ресурсы _g9ec от Enhanced/Gen9 версии, несовместимые с Legacy:\n" + join_unique(hits.gen9_g9ec),
                 "Logs reference _g9ec Enhanced/Gen9 assets incompatible with GTA V Legacy:\n" + join_unique(hits.gen9_g9ec)},
                {"1. Убедитесь, что игра запускается из чистой папки GTA V Legacy, а не GTA V Enhanced.\n"
                 "2. Удалите моды/редуксы, собранные для Enhanced Edition, и выполните проверку файлов игры.",
                 "1. Make sure you are launching clean GTA V Legacy rather than GTA V Enhanced.\n"
                 "2. Remove any Enhanced/Gen9 mods or Redux packs and verify GTA V Legacy game files."}
            });
        }

        if (!hits.invalid_vehicle_wheel.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_SIG_INVALID_VEHICLE_WHEEL",
                Category::Logs,
                Severity::Warning,
                {"Ошибка модели колёс транспорта (Invalid vehicle wheel drawable index)",
                 "Vehicle wheel model error (Invalid vehicle wheel drawable index)"},
                {"Обнаружены ошибки ассетов транспорта:\n" + join_unique(hits.invalid_vehicle_wheel),
                 "Vehicle wheel asset errors found:\n" + join_unique(hits.invalid_vehicle_wheel)},
                {"1. Очистите/перепроверьте кэш клиента в настройках Majestic Launcher.\n"
                 "2. Если установлены сторонние замены моделей транспорта/дисков — удалите их.",
                 "1. Verify/clear client cache via Majestic Launcher settings.\n"
                 "2. Remove any third-party custom vehicle or wheel replacements."}
            });
        }

        if (!hits.cef_gpu_errors.empty()) {
            any_crash_sig = true;
            out.findings.push_back(Finding{
                "LOG_CEF_GPU_ERRORS",
                Category::Logs,
                Severity::Warning,
                {"Ошибки CEF / GPU в cef.log", "CEF / GPU errors detected in cef.log"},
                {"Обнаружены ошибки браузерного интерфейса CEF:\n" + join_unique(hits.cef_gpu_errors),
                 "CEF browser/UI errors detected:\n" + join_unique(hits.cef_gpu_errors)},
                {"1. В настройках Majestic Launcher отключите «Аппаратное ускорение CEF» (cefUseHardwareAcceleration = false).\n"
                 "2. Обновите драйвер видеокарты и проверьте, не блокируют ли оверлеи процесс CEF.",
                 "1. Disable 'CEF Hardware Acceleration' (cefUseHardwareAcceleration = false) in Majestic Launcher settings.\n"
                 "2. Update your GPU driver and test with overlays disabled."}
            });
        }

        if (!hits.patcher_errors.empty()) {
            out.findings.push_back(Finding{
                "LOG_PATCHER_ERRORS",
                Category::Logs,
                Severity::Warning,
                {"Ошибки патчера в majestic-patcher.log", "Patcher errors in majestic-patcher.log"},
                {"Зафиксированы предупреждения/ошибки патчера:\n" + join_unique(hits.patcher_errors),
                 "Patcher warnings/errors recorded:\n" + join_unique(hits.patcher_errors)},
                {"Проверьте наличие свободного места на диске, отключите блокировку файлов антивирусом и выполните проверку целостности в Majestic Launcher.",
                 "Check free disk space, add antivirus exclusions, and run a file integrity check in Majestic Launcher."}
        });
        }

        if (!hits.service_errors.empty()) {
            out.findings.push_back(Finding{
                "LOG_SERVICE_ERRORS",
                Category::Logs,
                Severity::Warning,
                {"Ошибки сервиса в " + out.summary.latest_service_log_name,
                 "Service errors in " + out.summary.latest_service_log_name},
                {"Зафиксированы ошибки в логе сервиса:\n" + join_unique(hits.service_errors),
                 "Errors recorded in the latest service log:\n" + join_unique(hits.service_errors)},
                {"Перезапустите Majestic Launcher и убедитесь, что защитное ПО не блокирует службу лаунчера.",
                 "Restart Majestic Launcher and verify security software is not blocking the launcher service."}
            });
        }

        if (!any_crash_sig && hits.patcher_errors.empty() && hits.service_errors.empty()) {
            std::string scanned_ru = "Критических сигнатур вылетов в логах не найдено.";
            std::string scanned_en = "No critical crash signatures found in logs.";
            if (!out.summary.latest_client_log_name.empty()) {
                scanned_ru += " Проверен: " + out.summary.latest_client_log_name + ".";
                scanned_en += " Checked: " + out.summary.latest_client_log_name + ".";
            }
            out.findings.push_back(Finding{
                "LOG_CLEAN",
                Category::Logs,
                Severity::Ok,
                {"Критические сигнатуры вылетов в логах отсутствуют",
                 "No critical crash signatures in logs"},
                {scanned_ru, scanned_en},
                {"Действий не требуется.", "No action required."}
            });
        }

        // 3. Scan crashdumps folder (filenames & timestamps ONLY, never read .dmp/.zip bytes!)
        scan_crashdumps_directory(paths.multiplayer_dir / L"crashdumps", out);
    }

    return out;
}

} // namespace md
