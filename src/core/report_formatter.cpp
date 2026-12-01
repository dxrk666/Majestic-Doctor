#include "core/report_formatter.hpp"
#include "core/text_utils.hpp"

#include <sstream>

namespace md {

namespace {

const char* severity_tag(Severity s, Language lang) noexcept {
    switch (s) {
        case Severity::Error:   return lang == Language::Ru ? "[ОШИБКА]" : "[ERROR]";
        case Severity::Warning: return lang == Language::Ru ? "[ВНИМАНИЕ]" : "[WARNING]";
        case Severity::Info:    return lang == Language::Ru ? "[ИНФО]" : "[INFO]";
        case Severity::Ok:      return lang == Language::Ru ? "[ОК]" : "[OK]";
    }
    return "[INFO]";
}

const char* category_name(Category c, Language lang) noexcept {
    switch (c) {
        case Category::Paths:    return lang == Language::Ru ? "Пути и целостность" : "Paths & Integrity";
        case Category::Mods:     return lang == Language::Ru ? "DLL, моды и Upscaler" : "DLLs, Mods & Upscaler";
        case Category::Settings: return lang == Language::Ru ? "Настройки settings.xml" : "settings.xml";
        case Category::Logs:     return lang == Language::Ru ? "Логи и крашдампы" : "Logs & Crashdumps";
        case Category::System:   return lang == Language::Ru ? "Система, диски и оверлеи" : "System, Disks & Overlays";
    }
    return "";
}

} // namespace

std::string format_diagnostic_report_markdown(
    const DiagnosticReport& report,
    Language lang,
    const ReportSanitizer& sanitizer) {
    std::ostringstream oss;
    const bool ru = (lang == Language::Ru);

    oss << "# Majestic Doctor v" << report.app_version
        << (ru ? " — Отчёт диагностики" : " — Diagnostic Report") << "\n";
    oss << (ru ? "Дата: " : "Date: ") << report.timestamp_local << "\n";
    oss << (ru ? "Режим: Строго Read-Only (автоматически анонимизирован)\n\n"
               : "Mode: Strict Read-Only (automatically anonymized)\n\n");

    oss << "## " << (ru ? "Сводка" : "Summary") << "\n";
    oss << "- " << (ru ? "Ошибки: **" : "Errors: **") << report.count_severity(Severity::Error) << "**\n";
    oss << "- " << (ru ? "Предупреждения: **" : "Warnings: **") << report.count_severity(Severity::Warning) << "**\n";
    oss << "- " << (ru ? "Инфо: **" : "Info: **") << report.count_severity(Severity::Info) << "**\n";
    oss << "- " << (ru ? "ОК: **" : "OK: **") << report.count_severity(Severity::Ok) << "**\n\n";

    oss << "## " << (ru ? "Система и пути" : "System & Paths") << "\n";
    oss << "- OS: `" << report.system.windows_version << "`\n";
    if (report.system.gpu.detected) {
        oss << "- GPU: `" << report.system.gpu.name << "` ("
            << format_bytes_gb(report.system.gpu.dedicated_vram_bytes) << " VRAM)\n";
    }
    if (report.system.total_ram_bytes > 0) {
        oss << "- RAM: `" << format_bytes_gb(report.system.total_ram_bytes) << "`\n";
    }
    if (report.system.system_drive.available) {
        oss << "- " << (ru ? "Диск системы" : "System drive") << " (`" << report.system.system_drive.drive_label
            << "`): " << format_bytes_gb(report.system.system_drive.free_bytes) << " / "
            << format_bytes_gb(report.system.system_drive.total_bytes) << "\n";
    }
    if (!report.system.same_drive && report.system.gta_drive.available) {
        oss << "- " << (ru ? "Диск GTA V" : "GTA V drive") << " (`" << report.system.gta_drive.drive_label
            << "`): " << format_bytes_gb(report.system.gta_drive.free_bytes) << " / "
            << format_bytes_gb(report.system.gta_drive.total_bytes) << "\n";
    }
    oss << "- GTA V: `" << path_to_utf8(report.paths.gta_dir) << "`\n";
    oss << "- settings.xml: `" << path_to_utf8(report.paths.settings_xml) << "`\n";
    oss << "- Multiplayer: `" << path_to_utf8(report.paths.multiplayer_dir) << "`\n";

    if (report.logs.crashdumps.total_dmp_count > 0) {
        oss << "- " << (ru ? "Крашдампы (.dmp): " : "Crashdumps (.dmp): ")
            << report.logs.crashdumps.total_dmp_count;
        if (report.logs.crashdumps.latest.has_value()) {
            const auto& l = *report.logs.crashdumps.latest;
            oss << " (" << l.filename;
            if (!l.hex_address.empty()) {
                oss << ", addr=" << l.hex_address;
            }
            oss << ")";
        }
        oss << "\n";
    }
    oss << "\n";

    oss << "## " << (ru ? "Результаты проверок" : "Diagnostic Findings") << "\n\n";
    const Severity order[] = {Severity::Error, Severity::Warning, Severity::Info, Severity::Ok};
    for (Severity sev : order) {
        for (const auto& f : report.findings) {
            if (f.severity != sev) {
                continue;
            }
            oss << "### " << severity_tag(f.severity, lang) << " " << f.title.get(lang)
                << " (`" << f.id << "` | " << category_name(f.category, lang) << ")\n";
            oss << f.details.get(lang) << "\n";
            if (f.severity == Severity::Error || f.severity == Severity::Warning) {
                oss << "\n**" << (ru ? "Решение:" : "How to fix:") << "**\n"
                    << f.fix_steps.get(lang) << "\n";
            }
            oss << "\n";
        }
    }

    return sanitizer.sanitize(oss.str());
}

} // namespace md
