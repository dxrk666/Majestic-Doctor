#include "core/mods_checker.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace md {

namespace {

// Read-only PE VersionInfo query to inspect DLL description/product strings (e.g. ENBSeries vs ReShade).
std::string query_pe_version_hint(const std::filesystem::path& dll_path) {
    const std::wstring wpath = dll_path.wstring();
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(wpath.c_str(), &handle);
    if (size == 0 || size > 4u * 1024u * 1024u) {
        return {};
    }
    std::vector<BYTE> buffer(size);
    if (!GetFileVersionInfoW(wpath.c_str(), 0, size, buffer.data())) {
        return {};
    }

    struct LangCodePage {
        WORD language;
        WORD code_page;
    };
    LangCodePage* trans = nullptr;
    UINT trans_len = 0;
    std::wstring prefix = L"\\StringFileInfo\\040904b0\\";
    if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&trans), &trans_len) &&
        trans != nullptr && trans_len >= sizeof(LangCodePage)) {
        wchar_t buf[64]{};
        swprintf_s(buf, L"\\StringFileInfo\\%04x%04x\\", trans[0].language, trans[0].code_page);
        prefix = buf;
    }

    std::string combined;
    const wchar_t* keys[] = {L"ProductName", L"FileDescription", L"CompanyName"};
    for (const wchar_t* key : keys) {
        const std::wstring query = prefix + key;
        LPWSTR val = nullptr;
        UINT val_len = 0;
        if (VerQueryValueW(buffer.data(), query.c_str(), reinterpret_cast<LPVOID*>(&val), &val_len) &&
            val != nullptr && val_len > 0) {
            const std::size_t chars = (val_len > 0 && val[val_len - 1] == L'\0') ? (val_len - 1) : val_len;
            if (!combined.empty()) {
                combined += " | ";
            }
            combined += wide_to_utf8(std::wstring_view(val, chars));
        }
    }
    return combined;
}

std::string join_strings(const std::vector<std::string>& items, std::string_view sep) {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += sep;
        }
        out += items[i];
    }
    return out;
}

ModLocationInfo scan_mod_location(const std::string& label, const std::filesystem::path& dir) {
    ModLocationInfo info;
    info.label = label;
    info.directory = dir;

    std::error_code ec;
    if (dir.empty() || !std::filesystem::exists(dir, ec) || ec ||
        !std::filesystem::is_directory(dir, ec) || ec) {
        return info;
    }
    info.exists = true;

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        const std::string fname = path_to_utf8(entry.path().filename());
        std::error_code entry_ec;
        if (entry.is_directory(entry_ec) && !entry_ec) {
            if (iequals_ascii(fname, "enbseries")) {
                info.has_enb = true;
                info.enb_files.push_back(fname + "\\");
            }
            continue;
        }
        if (!entry.is_regular_file(entry_ec) || entry_ec) {
            continue;
        }

        if (iequals_ascii(fname, "dxgi.dll")) {
            info.has_dxgi_dll = true;
        } else if (iequals_ascii(fname, "d3d11.dll")) {
            info.has_d3d11_dll = true;
            const std::string hint = query_pe_version_hint(entry.path());
            if (icontains_ascii(hint, "enbseries") || icontains_ascii(hint, "vorontsov")) {
                info.has_enb = true;
                info.enb_files.push_back("d3d11.dll (ENBSeries)");
            }
        } else if (iequals_ascii(fname, "ReShade.log")) {
            info.has_reshade_log = true;
        } else if (iequals_ascii(fname, "ReShade.ini")) {
            info.has_reshade_ini = true;
        } else if (iequals_ascii(fname, "enbseries.ini") ||
                   iequals_ascii(fname, "enblocal.ini") ||
                   iequals_ascii(fname, "d3dcompiler_46e.dll") ||
                   iequals_ascii(fname, "enbhost.exe")) {
            info.has_enb = true;
            info.enb_files.push_back(fname);
        } else if (iequals_ascii(fname, "ScriptHookV.dll") ||
                   iequals_ascii(fname, "dinput8.dll") ||
                   iends_with_ascii(fname, ".asi")) {
            info.singleplayer_files.push_back(fname);
        } else if (iends_with_ascii(fname, ".addon64")) {
            info.addon64_files.push_back(fname);
            if (iequals_ascii(fname, "Majestic_Upscaler.addon64")) {
                info.has_majestic_upscaler = true;
            }
        }
    }

    std::sort(info.enb_files.begin(), info.enb_files.end());
    std::sort(info.singleplayer_files.begin(), info.singleplayer_files.end());
    std::sort(info.addon64_files.begin(), info.addon64_files.end());

    // Check Majestic Upscaler companions relative to this directory
    ec.clear();
    info.has_dlss_dll = std::filesystem::exists(dir / L"DLSS" / L"nvngx_dlss.dll", ec) && !ec;
    ec.clear();
    info.has_fsr_dll = std::filesystem::exists(dir / L"FSR" / L"amd_fidelityfx_dx12.dll", ec) && !ec;
    ec.clear();
    const auto ini_path = dir / L"Majestic_Upscaler.ini";
    info.has_upscaler_ini = std::filesystem::exists(ini_path, ec) && !ec;
    if (info.has_upscaler_ini) {
        const auto ini_read = read_text_file_bounded(ini_path, 256u * 1024u, false);
        info.upscaler_ini_readable = ini_read.ok;
    }

    return info;
}

} // namespace

ModsCheckResult run_mods_checks(const DiagnosticPaths& paths, const GpuInfo& gpu_info) {
    ModsCheckResult out;

    const std::filesystem::path graphics_dir =
        paths.multiplayer_dir.empty() ? std::filesystem::path{} : (paths.multiplayer_dir / L"mods" / L"graphics");

    out.locations.push_back(scan_mod_location("mods\\graphics", graphics_dir));
    out.locations.push_back(scan_mod_location("GTA V root", paths.gta_dir));

    bool any_dxgi = false;
    bool any_d3d11 = false;
    int dxgi_locations = 0;
    int d3d11_locations = 0;
    bool same_folder_dual_dll = false;
    bool any_enb = false;
    bool any_reshade = false;
    std::vector<std::string> dual_dll_details_ru;
    std::vector<std::string> dual_dll_details_en;
    std::vector<std::string> sp_details;
    std::vector<std::string> all_addons;
    std::vector<std::string> enb_details;

    bool any_upscaler = false;
    bool any_dlss = false;
    bool any_fsr = false;
    bool any_ini = false;
    bool any_ini_readable = false;
    std::vector<std::string> upscaler_locations;

    for (const auto& loc : out.locations) {
        if (!loc.exists) {
            continue;
        }
        if (loc.has_dxgi_dll) {
            any_dxgi = true;
            ++dxgi_locations;
        }
        if (loc.has_d3d11_dll) {
            any_d3d11 = true;
            ++d3d11_locations;
        }
        if (loc.has_dxgi_dll && loc.has_d3d11_dll) {
            same_folder_dual_dll = true;
            dual_dll_details_ru.push_back(loc.label + " (" + path_to_utf8(loc.directory) + "): dxgi.dll + d3d11.dll");
            dual_dll_details_en.push_back(loc.label + " (" + path_to_utf8(loc.directory) + "): dxgi.dll + d3d11.dll");
        }
        if (loc.has_enb) {
            any_enb = true;
            enb_details.push_back(loc.label + ": " + join_strings(loc.enb_files, ", "));
        }
        if (loc.has_dxgi_dll || loc.has_reshade_ini || loc.has_reshade_log || !loc.addon64_files.empty()) {
            any_reshade = true;
        }
        if (!loc.singleplayer_files.empty()) {
            sp_details.push_back(loc.label + ": " + join_strings(loc.singleplayer_files, ", "));
        }
        for (const auto& addon : loc.addon64_files) {
            all_addons.push_back("[" + loc.label + "] " + addon);
        }
        if (loc.has_majestic_upscaler) {
            any_upscaler = true;
            upscaler_locations.push_back(loc.label);
        }
        if (loc.has_dlss_dll) {
            any_dlss = true;
        }
        if (loc.has_fsr_dll) {
            any_fsr = true;
        }
        if (loc.has_upscaler_ini) {
            any_ini = true;
            if (loc.upscaler_ini_readable) {
                any_ini_readable = true;
            }
        }
    }

    out.has_any_majestic_upscaler = any_upscaler;
    out.has_any_reshade = any_reshade;

    bool found_problem = false;

    // 1. Simultaneous dxgi.dll and d3d11.dll (in same folder OR split across mods\graphics and GTA V root)
    if (same_folder_dual_dll || (any_dxgi && any_d3d11)) {
        found_problem = true;
        if (!same_folder_dual_dll) {
            dual_dll_details_ru.push_back("dxgi.dll и d3d11.dll разнесены между mods\\graphics и корнем GTA V.");
            dual_dll_details_en.push_back("dxgi.dll and d3d11.dll are split between mods\\graphics and GTA V root.");
        }
        out.findings.push_back(Finding{
            "MODS_DUAL_DXGI_D3D11",
            Category::Mods,
            Severity::Error,
            {"Конфликт DLL: одновременно присутствуют dxgi.dll и d3d11.dll",
             "DLL conflict: both dxgi.dll and d3d11.dll are present"},
            {"Обнаружен одновременный перехват DirectX через dxgi.dll и d3d11.dll:\n- " +
                 join_strings(dual_dll_details_ru, "\n- "),
             "Simultaneous DirectX hooks via dxgi.dll and d3d11.dll detected:\n- " +
                 join_strings(dual_dll_details_en, "\n- ")},
            {"1. Оставьте ТОЛЬКО один прокси-файл ReShade (обычно dxgi.dll) и только в одном месте (предпочтительно в Multiplayer\\mods\\graphics\\).\n"
             "2. Удалите лишний d3d11.dll (или перенесите в резервную папку вне игры) и перезапустите Majestic Launcher.",
             "1. Keep ONLY ONE ReShade proxy DLL (typically dxgi.dll) in ONE location (preferably Multiplayer\\mods\\graphics\\).\n"
             "2. Remove the extra d3d11.dll (or back it up outside the game folder) and restart Majestic Launcher."}
        });
    }

    // Also detect duplicated dxgi.dll or d3d11.dll in BOTH mods\graphics AND GTA V root
    if (dxgi_locations > 1 || d3d11_locations > 1) {
        found_problem = true;
        const std::string dup_name = (dxgi_locations > 1 && d3d11_locations > 1)
            ? "dxgi.dll, d3d11.dll"
            : (dxgi_locations > 1 ? "dxgi.dll" : "d3d11.dll");
        out.findings.push_back(Finding{
            "MODS_DUPLICATE_PROXY_BOTH_PATHS",
            Category::Mods,
            Severity::Error,
            {"Дубликат графического инжектора в обоих путях (" + dup_name + ")",
             "Duplicate graphics proxy DLL in both paths (" + dup_name + ")"},
            {"Файл " + dup_name + " найден одновременно в Multiplayer\\mods\\graphics\\ и в корне GTA V. Двойная загрузка ReShade почти гарантированно приводит к вылету при запуске.",
             "File " + dup_name + " exists in both Multiplayer\\mods\\graphics\\ and GTA V root. Double ReShade injection almost always causes a crash on startup."},
            {"1. Удалите копию ReShade (" + dup_name + ") из корня папки GTA V.\n"
             "2. Оставьте установку ReShade и аддоны только в Multiplayer\\mods\\graphics\\.",
             "1. Remove the duplicate ReShade DLL (" + dup_name + ") from the GTA V root folder.\n"
             "2. Keep ReShade and add-ons only inside Multiplayer\\mods\\graphics\\."}
        });
    }

    // 2. ENB + ReShade conflict
    if (any_enb && any_reshade) {
        found_problem = true;
        out.findings.push_back(Finding{
            "MODS_ENB_RESHADE_CONFLICT",
            Category::Mods,
            Severity::Error,
            {"Конфликт ENB и ReShade", "ENB + ReShade conflict detected"},
            {"Одновременно обнаружены файлы ENB и ReShade:\n- " + join_strings(enb_details, "\n- "),
             "Both ENB and ReShade components are present:\n- " + join_strings(enb_details, "\n- ")},
            {"1. Полностью удалите ENB (enbseries.ini, enblocal.ini, папку enbseries, d3dcompiler_46e.dll, ENB d3d11.dll) из корня GTA V и mods\\graphics.\n"
             "2. Для Majestic RP рекомендуется использовать чистый ReShade без ENB.",
             "1. Completely remove ENB (enbseries.ini, enblocal.ini, enbseries folder, d3dcompiler_46e.dll, ENB d3d11.dll) from GTA V root and mods\\graphics.\n"
             "2. Clean ReShade without ENB is strongly recommended for Majestic RP."}
        });
    } else if (any_enb) {
        found_problem = true;
        out.findings.push_back(Finding{
            "MODS_ENB_PRESENT",
            Category::Mods,
            Severity::Warning,
            {"Обнаружены файлы ENB", "ENB files detected"},
            {"Найдены компоненты ENB:\n- " + join_strings(enb_details, "\n- "),
             "ENB components found:\n- " + join_strings(enb_details, "\n- ")},
            {"ENB часто вызывает конфликты DirectX и вылеты в alt:V / Majestic RP. При вылетах временно уберите файлы ENB из папки игры.",
             "ENB frequently causes DirectX conflicts and crashes in alt:V / Majestic RP. If experiencing crashes, remove ENB files from the game folder."}
        });
    }

    // 3. Single-player GTA V leftovers (ScriptHookV.dll, dinput8.dll, *.asi)
    if (!sp_details.empty()) {
        found_problem = true;
        out.findings.push_back(Finding{
            "MODS_SINGLEPLAYER_LEFTOVERS",
            Category::Mods,
            Severity::Warning,
            {"Найдены хвосты одиночных модов GTA V (ScriptHookV / ASI)",
             "Single-player GTA V mod leftovers detected (ScriptHookV / ASI)"},
            {"Обнаружены файлы одиночных модов:\n- " + join_strings(sp_details, "\n- "),
             "Single-player mod files found:\n- " + join_strings(sp_details, "\n- ")},
            {"1. Удалите или перенесите в отдельную папку ScriptHookV.dll, dinput8.dll и все *.asi файлы.\n"
             "2. Они не работают в Majestic RP, но часто вызывают вылеты, ошибки инжекта и блокировки.",
             "1. Remove or move ScriptHookV.dll, dinput8.dll, and all *.asi files out of the game directories.\n"
             "2. Single-player script mods do not run in Majestic RP and often cause crashes or injection errors."}
        });
    }

    // 4. List all *.addon64 files
    if (!all_addons.empty()) {
        out.findings.push_back(Finding{
            "MODS_ADDON64_LIST",
            Category::Mods,
            Severity::Info,
            {"Обнаруженные ReShade-аддоны (*.addon64): " + std::to_string(all_addons.size()),
             "Detected ReShade add-ons (*.addon64): " + std::to_string(all_addons.size())},
            {"Список найденных аддонов:\n- " + join_strings(all_addons, "\n- "),
             "Discovered add-ons:\n- " + join_strings(all_addons, "\n- ")},
            {"Убедитесь, что установлен ReShade с полной поддержкой аддонов (Full Add-on Support) и нет дубликатов аддонов в двух папках.",
             "Verify that ReShade with Full Add-on Support is installed and add-ons are not duplicated across both folders."}
        });
    }

    // 5. Majestic_Upscaler.addon64 companion checks
    if (any_upscaler) {
        if (upscaler_locations.size() > 1) {
            found_problem = true;
            out.findings.push_back(Finding{
                "MODS_UPSCALER_DUPLICATED",
                Category::Mods,
                Severity::Error,
                {"Дубликат Majestic_Upscaler.addon64 в обоих путях",
                 "Duplicate Majestic_Upscaler.addon64 in both locations"},
                {"Majestic_Upscaler.addon64 найден одновременно в mods\\graphics и в корне GTA V.",
                 "Majestic_Upscaler.addon64 exists in both mods\\graphics and GTA V root."},
                {"Оставьте Majestic_Upscaler.addon64, папки DLSS/FSR и Majestic_Upscaler.ini только в одной папке (рекомендуется Multiplayer\\mods\\graphics\\).",
                 "Keep Majestic_Upscaler.addon64, DLSS/FSR folders, and Majestic_Upscaler.ini in only one folder (Multiplayer\\mods\\graphics\\ recommended)."}
            });
        }

        // Check DLSS\nvngx_dlss.dll (especially on NVIDIA RTX GPUs)
        if (!any_dlss) {
            if (gpu_info.is_nvidia_rtx) {
                found_problem = true;
                out.findings.push_back(Finding{
                    "MODS_UPSCALER_DLSS_MISSING",
                    Category::Mods,
                    Severity::Warning,
                    {"Для NVIDIA RTX отсутствует DLSS\\nvngx_dlss.dll",
                     "Missing DLSS\\nvngx_dlss.dll on NVIDIA RTX GPU"},
                    {"Установлен Majestic_Upscaler.addon64 и обнаружена видеокарта " + gpu_info.name +
                         ", но файл DLSS\\nvngx_dlss.dll не найден рядом с аддоном.",
                     "Majestic_Upscaler.addon64 is installed on " + gpu_info.name +
                         ", but DLSS\\nvngx_dlss.dll was not found alongside the add-on."},
                    {"1. Поместите nvngx_dlss.dll в подпапку DLSS\\ рядом с Majestic_Upscaler.addon64.\n"
                     "2. Без этого файла режим NVIDIA DLSS в Majestic Upscaler будет недоступен.",
                     "1. Place nvngx_dlss.dll inside the DLSS\\ subfolder next to Majestic_Upscaler.addon64.\n"
                     "2. Without this library, NVIDIA DLSS mode will be unavailable in Majestic Upscaler."}
                });
            } else {
                out.findings.push_back(Finding{
                    "MODS_UPSCALER_DLSS_NOT_PRESENT_INFO",
                    Category::Mods,
                    Severity::Info,
                    {"Файл DLSS\\nvngx_dlss.dll не найден", "DLSS\\nvngx_dlss.dll not present"},
                    {"Подпапка DLSS\\nvngx_dlss.dll отсутствует (для видеокарт без NVIDIA RTX используйте FSR).",
                     "DLSS\\nvngx_dlss.dll is absent (for non-RTX GPUs, use AMD FSR instead)."},
                    {"Если у вас видеокарта NVIDIA RTX, добавьте DLSS\\nvngx_dlss.dll рядом с Majestic_Upscaler.addon64.",
                     "If you have an NVIDIA RTX GPU, place DLSS\\nvngx_dlss.dll next to Majestic_Upscaler.addon64."}
                });
            }
        }

        // Check FSR\amd_fidelityfx_dx12.dll
        if (!any_fsr) {
            found_problem = true;
            out.findings.push_back(Finding{
                "MODS_UPSCALER_FSR_MISSING",
                Category::Mods,
                Severity::Warning,
                {"Отсутствует FSR\\amd_fidelityfx_dx12.dll для Majestic Upscaler",
                 "Missing FSR\\amd_fidelityfx_dx12.dll for Majestic Upscaler"},
                {"Найден Majestic_Upscaler.addon64, но библиотека FSR\\amd_fidelityfx_dx12.dll не обнаружена.",
                 "Majestic_Upscaler.addon64 is present, but FSR\\amd_fidelityfx_dx12.dll was not found."},
                {"1. Поместите amd_fidelityfx_dx12.dll в подпапку FSR\\ рядом с Majestic_Upscaler.addon64.\n"
                 "2. Эта библиотека необходима для работы AMD FSR и генерации кадров.",
                 "1. Place amd_fidelityfx_dx12.dll inside the FSR\\ subfolder next to Majestic_Upscaler.addon64.\n"
                 "2. This library is required for AMD FSR upscaling and frame generation."}
            });
        }

        // Check Majestic_Upscaler.ini presence & readability
        if (!any_ini) {
            out.findings.push_back(Finding{
                "MODS_UPSCALER_INI_MISSING",
                Category::Mods,
                Severity::Warning,
                {"Не найден конфиг Majestic_Upscaler.ini", "Majestic_Upscaler.ini not found"},
                {"Majestic_Upscaler.addon64 установлен, но файл конфигурации Majestic_Upscaler.ini отсутствует рядом с аддоном.",
                 "Majestic_Upscaler.addon64 is installed, but Majestic_Upscaler.ini was not found beside it."},
                {"1. Убедитесь, что распаковали архив Majestic Upscaler полностью (включая Majestic_Upscaler.ini).\n"
                 "2. Либо запустите игру один раз — если права на запись есть, конфиг может создаться автоматически.",
                 "1. Ensure you extracted the full Majestic Upscaler package including Majestic_Upscaler.ini.\n"
                 "2. Or launch the game once so the add-on can generate a default config if permitted."}
            });
        } else if (!any_ini_readable) {
            found_problem = true;
            out.findings.push_back(Finding{
                "MODS_UPSCALER_INI_UNREADABLE",
                Category::Mods,
                Severity::Error,
                {"Файл Majestic_Upscaler.ini недоступен для чтения",
                 "Majestic_Upscaler.ini cannot be read"},
                {"Majestic_Upscaler.ini существует, но его не удалось прочитать.",
                 "Majestic_Upscaler.ini exists but could not be opened for reading."},
                {"Проверьте права доступа к файлу и убедитесь, что антивирус не блокирует Majestic_Upscaler.ini.",
                 "Check file permissions and ensure antivirus is not blocking Majestic_Upscaler.ini."}
            });
        }

        if (any_ini_readable && (any_dlss || any_fsr)) {
            std::string libs;
            if (any_dlss && any_fsr) {
                libs = "DLSS + FSR";
            } else if (any_dlss) {
                libs = "DLSS";
            } else {
                libs = "FSR";
            }
            out.findings.push_back(Finding{
                "MODS_UPSCALER_READY",
                Category::Mods,
                Severity::Ok,
                {"Majestic Upscaler укомплектован (" + libs + ")",
                 "Majestic Upscaler files verified (" + libs + ")"},
                {"Обнаружен Majestic_Upscaler.addon64, читаемый Majestic_Upscaler.ini и библиотеки: " + libs + ".",
                 "Found Majestic_Upscaler.addon64, readable Majestic_Upscaler.ini, and libraries: " + libs + "."},
                {"Действий не требуется.", "No action required."}
            });
        }
    }

    if (!found_problem) {
        out.findings.push_back(Finding{
            "MODS_CONFLICTS_NONE",
            Category::Mods,
            Severity::Ok,
            {"Конфликты DLL и одиночных модов не обнаружены",
             "No DLL or single-player mod conflicts detected"},
            {"Проверены оба пути (Multiplayer\\mods\\graphics и корень GTA V): дубликатов dxgi/d3d11, конфликтов ENB и хвостов ScriptHookV/ASI не найдено.",
             "Checked both Multiplayer\\mods\\graphics and GTA V root: no dxgi/d3d11 duplicates, ENB conflicts, or ScriptHookV/ASI leftovers found."},
            {"Действий не требуется.", "No action required."}
        });
    }

    return out;
}

} // namespace md
