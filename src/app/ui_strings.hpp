#pragma once

#include "core/types.hpp"

namespace md::ui {

struct Strings {
    const char* app_subtitle;
    const char* readonly_badge;
    const char* paths_section;
    const char* gta_label;
    const char* settings_label;
    const char* multiplayer_label;
    const char* browse_btn;
    const char* autodetect_btn;
    const char* run_btn;
    const char* scanning_btn;
    const char* filter_all;
    const char* filter_errors;
    const char* filter_warnings;
    const char* filter_info;
    const char* filter_ok;
    const char* summary_errors;
    const char* summary_warnings;
    const char* summary_info;
    const char* summary_ok;
    const char* expand_all;
    const char* collapse_all;
    const char* welcome_title;
    const char* welcome_body;
    const char* no_matches;
    const char* details_label;
    const char* fix_label;
    const char* copy_report_btn;
    const char* save_txt_btn;
    const char* open_game_btn;
    const char* open_logs_btn;
    const char* status_copied;
    const char* status_copy_failed;
    const char* status_saved;
    const char* status_save_failed;
    const char* status_folder_missing;
    const char* status_scan_done;
    const char* status_autodetected;
    const char* sev_error;
    const char* sev_warning;
    const char* sev_info;
    const char* sev_ok;
    const char* cat_paths;
    const char* cat_mods;
    const char* cat_settings;
    const char* cat_logs;
    const char* cat_system;
    const char* dialog_pick_gta;
    const char* dialog_pick_settings;
    const char* dialog_pick_multiplayer;
    const char* dialog_save_report;
};

[[nodiscard]] inline const Strings& get_strings(Language lang) noexcept {
    static constexpr Strings kRu = {
        "Диагностика GTA V Legacy, ReShade и Majestic RP",
        "Только чтение",
        "Пути диагностики",
        "GTA V Legacy",
        "settings.xml",
        "Multiplayer",
        "Обзор...",
        "Автопоиск",
        "Запустить диагностику",
        "Сканирование...",
        "Все",
        "Ошибки",
        "Предупреждения",
        "Инфо",
        "ОК",
        "Ошибки",
        "Предупреждения",
        "Инфо",
        "ОК",
        "Раскрыть все",
        "Свернуть все",
        "Готово к проверке системы и файлов игры",
        "Нажмите «Запустить диагностику», чтобы проверить пути GTA V Legacy, конфликты DLL/модов, настройки settings.xml, логи ReShade / Majestic и активные оверлеи.\nУтилита работает строго в режиме чтения и не изменяет файлы игры.",
        "По выбранному фильтру находок нет.",
        "Что обнаружено",
        "Пошаговое решение",
        "Скопировать отчёт (для поддержки)",
        "Сохранить .txt",
        "Открыть папку игры",
        "Открыть папку логов",
        "Анонимизированный отчёт скопирован в буфер обмена (готов для Discord / форума).",
        "Не удалось скопировать отчёт в буфер обмена.",
        "Анонимизированный отчёт сохранён: ",
        "Не удалось сохранить файл отчёта.",
        "Указанная папка не существует.",
        "Диагностика завершена.",
        "Пути определены автоматически.",
        "ОШИБКА",
        "ВНИМАНИЕ",
        "ИНФО",
        "ОК",
        "Пути",
        "Моды / DLL",
        "Настройки",
        "Логи",
        "Система",
        "Выберите папку Grand Theft Auto V (с GTA5.exe)",
        "Выберите файл settings.xml",
        "Выберите папку Majestic Multiplayer",
        "Сохранить отчёт Majestic Doctor"
    };

    static constexpr Strings kEn = {
        "GTA V Legacy, ReShade & Majestic RP Diagnostics",
        "Read-Only",
        "Diagnostic Paths",
        "GTA V Legacy",
        "settings.xml",
        "Multiplayer",
        "Browse...",
        "Auto-Detect",
        "Run Diagnostics",
        "Scanning...",
        "All",
        "Errors",
        "Warnings",
        "Info",
        "OK",
        "Errors",
        "Warnings",
        "Info",
        "OK",
        "Expand All",
        "Collapse All",
        "Ready to inspect your GTA V Legacy & Majestic RP setup",
        "Click 'Run Diagnostics' to check GTA V Legacy paths, DLL/mod conflicts, settings.xml, ReShade / Majestic logs, crashdumps, and active overlays.\nThis utility is strictly read-only and never modifies game files.",
        "No findings match the selected severity filter.",
        "Details",
        "How to Fix",
        "Copy Report (for Support)",
        "Save .txt",
        "Open Game Folder",
        "Open Logs Folder",
        "Anonymized Markdown report copied to clipboard (ready for Discord / support).",
        "Failed to copy report to clipboard.",
        "Anonymized report saved: ",
        "Failed to save report file.",
        "Target folder does not exist.",
        "Diagnostics complete.",
        "Paths auto-detected.",
        "ERROR",
        "WARNING",
        "INFO",
        "OK",
        "Paths",
        "Mods / DLLs",
        "Settings",
        "Logs",
        "System",
        "Select Grand Theft Auto V folder (containing GTA5.exe)",
        "Select GTA V settings.xml",
        "Select Majestic Multiplayer directory",
        "Save Majestic Doctor Report"
    };

    return lang == Language::Ru ? kRu : kEn;
}

} // namespace md::ui
