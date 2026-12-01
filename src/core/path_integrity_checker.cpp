#include "core/path_integrity_checker.hpp"
#include "core/json_parser.hpp"
#include "core/text_utils.hpp"

#include <filesystem>
#include <sstream>

namespace md {

namespace {

std::string json_scalar_to_string(const JsonValue& val) {
    if (const auto* b = val.as_bool()) {
        return *b ? "true" : "false";
    }
    if (const auto* s = val.as_string()) {
        return *s;
    }
    if (const auto* n = val.as_number()) {
        std::ostringstream oss;
        oss << *n;
        return oss.str();
    }
    if (val.is_null()) {
        return "null";
    }
    return "<object/array>";
}

} // namespace

PathIntegrityResult run_path_integrity_checks(const DiagnosticPaths& paths) {
    PathIntegrityResult out;
    std::error_code ec;

    // 1. GTA V Legacy directory & executable checks
    if (paths.gta_dir.empty()) {
        out.findings.push_back(Finding{
            "PATH_GTA_MISSING",
            Category::Paths,
            Severity::Error,
            {"Папка GTA V Legacy не найдена", "GTA V Legacy folder not found"},
            {"Не удалось автоматически определить путь к Grand Theft Auto V через реестр и логи клиента.",
             "Could not auto-detect Grand Theft Auto V via the Windows Registry or client logs."},
            {"1. Нажмите «Обзор...» рядом с полем GTA V и укажите папку, в которой находится файл GTA5.exe.\n"
             "2. Убедитесь, что установлена именно GTA V Legacy (а не только GTA V Enhanced).",
             "1. Click 'Browse...' next to the GTA V field and select the folder containing GTA5.exe.\n"
             "2. Make sure GTA V Legacy is installed (not only GTA V Enhanced)."}
        });
    } else if (!std::filesystem::exists(paths.gta_dir, ec) || ec ||
               !std::filesystem::is_directory(paths.gta_dir, ec) || ec) {
        const std::string p_str = path_to_utf8(paths.gta_dir);
        out.findings.push_back(Finding{
            "PATH_GTA_NOT_FOUND",
            Category::Paths,
            Severity::Error,
            {"Указанная папка GTA V не существует", "Specified GTA V folder does not exist"},
            {"Папка не найдена на диске: " + p_str,
             "Folder does not exist on disk: " + p_str},
            {"1. Проверьте, подключён ли диск с игрой.\n"
             "2. Выберите актуальную папку GTA V Legacy через кнопку «Обзор...».",
             "1. Verify the drive containing the game is connected.\n"
             "2. Select the valid GTA V Legacy directory via 'Browse...'."}
        });
    } else {
        const bool has_legacy = std::filesystem::exists(paths.gta_dir / L"GTA5.exe", ec) && !ec;
        ec.clear();
        const bool has_enhanced = std::filesystem::exists(paths.gta_dir / L"GTA5_Enhanced.exe", ec) && !ec;
        ec.clear();

        if (!has_legacy && has_enhanced) {
            out.findings.push_back(Finding{
                "PATH_GTA_ENHANCED_ONLY",
                Category::Paths,
                Severity::Error,
                {"Найдена GTA V Enhanced вместо GTA V Legacy",
                 "GTA V Enhanced found instead of GTA V Legacy"},
                {"В выбранной папке обнаружен GTA5_Enhanced.exe, но отсутствует GTA5.exe. Majestic RP работает на GTA V Legacy.",
                 "Found GTA5_Enhanced.exe in the selected folder, but GTA5.exe is missing. Majestic RP requires GTA V Legacy."},
                {"1. Установите в Steam / Epic Games / Rockstar Launcher версию Grand Theft Auto V Legacy.\n"
                 "2. В настройках Majestic Launcher укажите путь именно к папке с GTA5.exe.",
                 "1. Install Grand Theft Auto V Legacy in Steam / Epic Games / Rockstar Launcher.\n"
                 "2. Point Majestic Launcher to the folder containing GTA5.exe."}
            });
        } else if (has_legacy && has_enhanced) {
            out.findings.push_back(Finding{
                "PATH_GTA_ENHANCED_COEXIST",
                Category::Paths,
                Severity::Warning,
                {"Обнаружен GTA5_Enhanced.exe рядом с GTA5.exe",
                 "GTA5_Enhanced.exe found alongside GTA5.exe"},
                {"В папке GTA V присутствуют оба исполняемых файла (GTA5.exe и GTA5_Enhanced.exe). Смешивание файлов Legacy и Enhanced вызывает вылеты (_g9ec / RPF mismatch).",
                 "Both GTA5.exe and GTA5_Enhanced.exe exist in the same folder. Mixing Legacy and Enhanced files causes crashes (_g9ec / RPF mismatch)."},
                {"1. Убедитесь, что GTA V Legacy и GTA V Enhanced установлены в разные папки.\n"
                 "2. Выполните проверку целостности файлов GTA V Legacy в лаунчере.",
                 "1. Ensure GTA V Legacy and GTA V Enhanced are installed in separate directories.\n"
                 "2. Verify integrity of GTA V Legacy game files in your store launcher."}
            });
        } else if (!has_legacy) {
            out.findings.push_back(Finding{
                "PATH_GTA_EXE_MISSING",
                Category::Paths,
                Severity::Error,
                {"В папке игры отсутствует GTA5.exe", "GTA5.exe is missing in the game folder"},
                {"Папка существует, но файл GTA5.exe не найден: " + path_to_utf8(paths.gta_dir),
                 "Folder exists, but GTA5.exe was not found: " + path_to_utf8(paths.gta_dir)},
                {"1. Укажите корневую папку GTA V Legacy (где лежит GTA5.exe).\n"
                 "2. Если файл удалён антивирусом — восстановите его и выполните проверку файлов игры.",
                 "1. Select the root GTA V Legacy directory containing GTA5.exe.\n"
                 "2. If quarantined by antivirus, restore it and verify game files."}
            });
        } else {
            std::string source_suffix;
            if (!paths.gta_discovery_source.empty()) {
                source_suffix = " [" + paths.gta_discovery_source + "]";
            }
            out.findings.push_back(Finding{
                "PATH_GTA_OK",
                Category::Paths,
                Severity::Ok,
                {"GTA V Legacy обнаружена", "GTA V Legacy detected"},
                {"Найден GTA5.exe в папке: " + path_to_utf8(paths.gta_dir) + source_suffix,
                 "Found GTA5.exe in: " + path_to_utf8(paths.gta_dir) + source_suffix},
                {"Действий не требуется.", "No action required."}
            });
        }
    }

    // 2. settings.xml existence
    if (paths.settings_xml.empty() || !std::filesystem::exists(paths.settings_xml, ec) || ec) {
        out.findings.push_back(Finding{
            "PATH_SETTINGS_MISSING",
            Category::Paths,
            Severity::Warning,
            {"Файл settings.xml не найден", "settings.xml not found"},
            {"Не найден файл настроек GTA V: " +
                 (paths.settings_xml.empty() ? std::string("<не указан>") : path_to_utf8(paths.settings_xml)),
             "GTA V settings file not found: " +
                 (paths.settings_xml.empty() ? std::string("<not set>") : path_to_utf8(paths.settings_xml))},
            {"1. Запустите одиночную GTA V Legacy хотя бы один раз до главного меню, чтобы игра создала settings.xml.\n"
             "2. Либо выберите settings.xml вручную через кнопку «Обзор...».",
             "1. Launch GTA V Legacy single-player once to the main menu so the game generates settings.xml.\n"
             "2. Or browse to your settings.xml manually using 'Browse...'."}
        });
    } else {
        out.findings.push_back(Finding{
            "PATH_SETTINGS_OK",
            Category::Paths,
            Severity::Ok,
            {"Файл settings.xml найден", "settings.xml found"},
            {"Путь: " + path_to_utf8(paths.settings_xml),
             "Path: " + path_to_utf8(paths.settings_xml)},
            {"Действий не требуется.", "No action required."}
        });
    }

    // 3. Majestic Multiplayer directory & majestic.json
    ec.clear();
    if (paths.multiplayer_dir.empty() ||
        !std::filesystem::exists(paths.multiplayer_dir, ec) || ec ||
        !std::filesystem::is_directory(paths.multiplayer_dir, ec) || ec) {
        out.findings.push_back(Finding{
            "PATH_MULTIPLAYER_MISSING",
            Category::Paths,
            Severity::Error,
            {"Папка Majestic Multiplayer не найдена", "Majestic Multiplayer folder not found"},
            {"Не найдена директория: " +
                 (paths.multiplayer_dir.empty() ? std::string("<не указана>") : path_to_utf8(paths.multiplayer_dir)),
             "Directory not found: " +
                 (paths.multiplayer_dir.empty() ? std::string("<not set>") : path_to_utf8(paths.multiplayer_dir))},
            {"1. Если вы переносили кэш Majestic Launcher на другой диск, укажите папку Multiplayer через «Обзор...».\n"
             "2. Если лаунчер ещё не запускался — запустите Majestic Launcher для инициализации файлов.",
             "1. If you moved the Majestic Launcher cache to another drive, pick the Multiplayer folder via 'Browse...'.\n"
             "2. Otherwise launch Majestic Launcher once to initialize its files."}
        });
    } else {
        out.findings.push_back(Finding{
            "PATH_MULTIPLAYER_OK",
            Category::Paths,
            Severity::Ok,
            {"Папка Majestic Multiplayer найдена", "Majestic Multiplayer folder found"},
            {"Путь: " + path_to_utf8(paths.multiplayer_dir),
             "Path: " + path_to_utf8(paths.multiplayer_dir)},
            {"Действий не требуется.", "No action required."}
        });

        const auto majestic_json_path = paths.multiplayer_dir / L"majestic.json";
        ec.clear();
        if (!std::filesystem::exists(majestic_json_path, ec) || ec) {
            out.findings.push_back(Finding{
                "PATH_MAJESTIC_JSON_MISSING",
                Category::Paths,
                Severity::Warning,
                {"Файл majestic.json отсутствует", "majestic.json is missing"},
                {"В папке Multiplayer не найден конфигурационный файл majestic.json.",
                 "Configuration file majestic.json was not found inside the Multiplayer directory."},
                {"1. Запустите Majestic Launcher и откройте настройки, чтобы конфиг пересоздался.\n"
                 "2. Если кэш повреждён, выполните проверку файлов в Majestic Launcher.",
                 "1. Start Majestic Launcher and open settings so the config is regenerated.\n"
                 "2. If cache is corrupted, run a file integrity check in Majestic Launcher."}
            });
        } else {
            out.majestic_json.exists = true;
            const auto read_res = read_text_file_bounded(majestic_json_path, 2u * 1024u * 1024u, false);
            if (!read_res.ok) {
                out.majestic_json.parse_error = read_res.error;
                out.findings.push_back(Finding{
                    "PATH_MAJESTIC_JSON_UNREADABLE",
                    Category::Paths,
                    Severity::Error,
                    {"Не удалось прочитать majestic.json", "Failed to read majestic.json"},
                    {"Ошибка чтения файла majestic.json: " + read_res.error,
                     "Failed reading majestic.json: " + read_res.error},
                    {"1. Закройте Majestic Launcher и проверьте права доступа к папке Multiplayer.\n"
                     "2. Убедитесь, что антивирус не блокирует файл.",
                     "1. Close Majestic Launcher and verify file permissions for the Multiplayer folder.\n"
                     "2. Ensure antivirus is not locking the file."}
                });
            } else {
                const auto parsed = parse_json(read_res.content);
                if (!parsed.ok || !parsed.root.is_object()) {
                    out.majestic_json.valid_json = false;
                    out.majestic_json.parse_error = parsed.ok
                        ? "Root JSON element is not an object"
                        : (parsed.error + " (line " + std::to_string(parsed.line) +
                           ", col " + std::to_string(parsed.column) + ")");
                    out.findings.push_back(Finding{
                        "PATH_MAJESTIC_JSON_INVALID",
                        Category::Paths,
                        Severity::Error,
                        {"Повреждённый JSON в majestic.json", "Corrupted JSON in majestic.json"},
                        {"Синтаксическая ошибка в majestic.json: " + out.majestic_json.parse_error,
                         "Syntax error in majestic.json: " + out.majestic_json.parse_error},
                        {"1. Закройте Majestic Launcher.\n"
                         "2. Сделайте резервную копию majestic.json, затем удалите повреждённый файл и перезапустите лаунчер для создания чистого конфига.",
                         "1. Close Majestic Launcher.\n"
                         "2. Back up majestic.json, remove the corrupted file, and restart the launcher to regenerate a clean config."}
                    });
                } else {
                    out.majestic_json.valid_json = true;
                    const auto* obj = parsed.root.as_object();
                    if (obj != nullptr) {
                        for (const auto& [k, v] : *obj) {
                            if (iequals_ascii(k, "cefUseHardwareAcceleration") && v.is_bool()) {
                                out.majestic_json.cef_hardware_acceleration = *v.as_bool();
                            }
                            if (v.is_bool() || v.is_number() || v.is_string()) {
                                out.majestic_json.flags.emplace_back(k, json_scalar_to_string(v));
                            }
                        }
                    }

                    std::string flags_ru = "JSON синтаксически корректен.";
                    std::string flags_en = "JSON syntax is valid.";
                    if (out.majestic_json.cef_hardware_acceleration.has_value()) {
                        const bool hw = *out.majestic_json.cef_hardware_acceleration;
                        flags_ru += std::string(" cefUseHardwareAcceleration = ") + (hw ? "true" : "false") + ".";
                        flags_en += std::string(" cefUseHardwareAcceleration = ") + (hw ? "true" : "false") + ".";
                    }
                    out.findings.push_back(Finding{
                        "PATH_MAJESTIC_JSON_OK",
                        Category::Paths,
                        Severity::Ok,
                        {"Конфиг majestic.json валиден", "majestic.json is valid"},
                        {flags_ru, flags_en},
                        {"Действий не требуется.", "No action required."}
                    });

                    if (out.majestic_json.cef_hardware_acceleration.has_value() &&
                        *out.majestic_json.cef_hardware_acceleration) {
                        out.findings.push_back(Finding{
                            "MAJESTIC_CEF_HWACCEL_ENABLED",
                            Category::Paths,
                            Severity::Info,
                            {"Включено аппаратное ускорение CEF (cefUseHardwareAcceleration = true)",
                             "CEF hardware acceleration is enabled (cefUseHardwareAcceleration = true)"},
                            {"В majestic.json флаг cefUseHardwareAcceleration установлен в true. При проблемах с интерфейсом, чёрным экраном меню или ошибками в cef.log отключение этого параметра часто решает проблему.",
                             "cefUseHardwareAcceleration is set to true in majestic.json. If you see UI freezes, black menus, or GPU errors in cef.log, disabling it often helps."},
                            {"Если наблюдаются зависания интерфейса/планшета или ошибки CEF GPU — откройте настройки Majestic Launcher и отключите «Аппаратное ускорение CEF».",
                             "If you experience in-game UI freezes or CEF GPU errors, open Majestic Launcher settings and disable 'CEF Hardware Acceleration'."}
                        });
                    }
                }
            }
        }
    }

    // 4. Check Cyrillic / non-ASCII / special characters in all configured paths
    struct NamedPath {
        const char* label_ru;
        const char* label_en;
        const std::filesystem::path* path;
    };
    const NamedPath check_list[] = {
        {"GTA V", "GTA V", &paths.gta_dir},
        {"settings.xml", "settings.xml", &paths.settings_xml},
        {"Multiplayer", "Multiplayer", &paths.multiplayer_dir}
    };

    std::string bad_ru;
    std::string bad_en;
    for (const auto& item : check_list) {
        if (item.path->empty()) {
            continue;
        }
        const auto check = inspect_path_characters(*item.path);
        if (check.has_non_ascii || check.has_special_chars) {
            if (!bad_ru.empty()) {
                bad_ru += "\n";
                bad_en += "\n";
            }
            std::string reason_ru;
            std::string reason_en;
            if (check.has_non_ascii && check.has_special_chars) {
                reason_ru = "кириллица/не-ASCII и спецсимволы (" + check.offending_chars + ")";
                reason_en = "non-ASCII/Cyrillic and special chars (" + check.offending_chars + ")";
            } else if (check.has_non_ascii) {
                reason_ru = "кириллица или не-ASCII символы";
                reason_en = "Cyrillic or non-ASCII characters";
            } else {
                reason_ru = "спецсимволы (" + check.offending_chars + ")";
                reason_en = "special characters (" + check.offending_chars + ")";
            }
            bad_ru += std::string("- ") + item.label_ru + ": " + path_to_utf8(*item.path) + " [" + reason_ru + "]";
            bad_en += std::string("- ") + item.label_en + ": " + path_to_utf8(*item.path) + " [" + reason_en + "]";
        }
    }

    if (!bad_ru.empty()) {
        out.findings.push_back(Finding{
            "PATH_NON_ASCII_OR_SPECIAL",
            Category::Paths,
            Severity::Warning,
            {"Кириллица или спецсимволы в путях", "Cyrillic or special characters detected in paths"},
            {"Обнаружены потенциально проблемные символы в путях:\n" + bad_ru,
             "Potentially problematic characters detected in paths:\n" + bad_en},
            {"1. Рекомендуется устанавливать GTA V и кэш Majestic Launcher в пути только на латинице (например, D:\\Games\\GTAV и D:\\MajesticCache).\n"
             "2. Шейдеры ReShade, Majestic Upscaler и загрузчики DLL иногда не могут открывать файлы по путям с кириллицей или символами #, %, !, &.",
             "1. Install GTA V and the Majestic Launcher cache in ASCII-only paths (e.g., D:\\Games\\GTAV and D:\\MajesticCache).\n"
             "2. ReShade shaders, Majestic Upscaler, and DLL loaders can fail when paths contain Cyrillic or special characters (#, %, !, &)."}
        });
    }

    return out;
}

} // namespace md
