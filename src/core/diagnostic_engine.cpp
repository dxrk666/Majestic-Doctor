#include "core/diagnostic_engine.hpp"
#include "core/logs_checker.hpp"
#include "core/mods_checker.hpp"
#include "core/path_integrity_checker.hpp"
#include "core/settings_checker.hpp"
#include "core/system_checker.hpp"
#include "core/text_utils.hpp"

#include <algorithm>

namespace md {

namespace {

void append_findings(std::vector<Finding>& dst, std::vector<Finding>&& src) {
    dst.reserve(dst.size() + src.size());
    for (auto& f : src) {
        dst.push_back(std::move(f));
    }
}

} // namespace

DiagnosticReport run_full_diagnostics(
    const DiagnosticPaths& paths,
    const DiagnosticOptions& options) {
    DiagnosticReport report;
#ifdef MAJESTIC_DOCTOR_VERSION
    report.app_version = MAJESTIC_DOCTOR_VERSION;
#else
    report.app_version = "1.0.0";
#endif
    report.timestamp_local = current_local_timestamp();
    report.paths = paths;

    // 1. Probe or use injected system info (needed by mods & settings checkers for GPU RTX/VRAM context)
    if (options.override_system_info.has_value()) {
        report.system = *options.override_system_info;
    } else {
        report.system = probe_live_system_info(paths.gta_dir);
    }

    // 2. Module 1: Paths & Integrity (GTA V Legacy, settings.xml, Multiplayer\, majestic.json, non-ASCII paths)
    auto path_res = run_path_integrity_checks(paths);
    report.majestic_json = std::move(path_res.majestic_json);
    append_findings(report.findings, std::move(path_res.findings));

    // 3. Module 2: DLL conflicts, ENB, single-player leftovers, *.addon64, Majestic Upscaler
    auto mods_res = run_mods_checks(paths, report.system.gpu);
    report.mod_locations = std::move(mods_res.locations);
    append_findings(report.findings, std::move(mods_res.findings));

    // 4. Module 3: settings.xml graphics settings analysis
    auto settings_res = run_settings_checks(
        paths.settings_xml,
        mods_res.has_any_majestic_upscaler,
        report.system.gpu);
    report.settings = std::move(settings_res.summary);
    append_findings(report.findings, std::move(settings_res.findings));

    // 5. Module 4: ReShade.log (both paths), Multiplayer\logs\*, and Multiplayer\crashdumps\*.dmp metadata
    auto logs_res = run_logs_checks(paths);
    report.logs = std::move(logs_res.summary);
    append_findings(report.findings, std::move(logs_res.findings));

    // 6. Module 5: System, disks, and active overlay processes
    auto sys_findings = evaluate_system_info(report.system);
    append_findings(report.findings, std::move(sys_findings));

    // Stable sort findings by severity (Error -> Warning -> Info -> Ok) while keeping module order inside each group
    std::stable_sort(
        report.findings.begin(),
        report.findings.end(),
        [](const Finding& a, const Finding& b) {
            return static_cast<int>(a.severity) < static_cast<int>(b.severity);
        });

    return report;
}

} // namespace md
