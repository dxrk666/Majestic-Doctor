#include "core/diagnostic_engine.hpp"
#include "core/json_parser.hpp"
#include "core/logs_checker.hpp"
#include "core/mods_checker.hpp"
#include "core/path_discovery.hpp"
#include "core/path_integrity_checker.hpp"
#include "core/report_formatter.hpp"
#include "core/report_sanitizer.hpp"
#include "core/settings_checker.hpp"
#include "core/system_checker.hpp"
#include "core/text_utils.hpp"
#include "core/xml_parser.hpp"

#include <Windows.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define EXPECT(expr) expect((expr), #expr, __LINE__)

struct TempDirGuard {
    std::filesystem::path root;

    explicit TempDirGuard(const std::wstring& tag) {
        const auto base = std::filesystem::temp_directory_path();
        const auto pid = static_cast<unsigned long>(GetCurrentProcessId());
        const auto tick = static_cast<unsigned long long>(GetTickCount64());
        root = base / (L"MajesticDoctorTest_" + tag + L"_" + std::to_wstring(pid) + L"_" + std::to_wstring(tick));
        std::filesystem::create_directories(root);
    }

    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
};

void write_fixture(const std::filesystem::path& p, std::string_view content) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::out | std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

const md::Finding* find_by_id(const std::vector<md::Finding>& findings, std::string_view id) {
    for (const auto& f : findings) {
        if (f.id == id) {
            return &f;
        }
    }
    return nullptr;
}

void test_json_and_paths_module() {
    TempDirGuard tmp(L"Paths");
    const auto gta_dir = tmp.root / L"GTAV";
    const auto mp_dir = tmp.root / L"Multiplayer";
    const auto settings_file = tmp.root / L"settings.xml";

    // Case 1: Valid GTA V Legacy + valid majestic.json with cefUseHardwareAcceleration=true
    write_fixture(gta_dir / L"GTA5.exe", "MZ");
    write_fixture(settings_file, "<Settings><graphics><DX_Version value=\"2\" /></graphics></Settings>");
    write_fixture(mp_dir / L"majestic.json", R"({"cefUseHardwareAcceleration": true, "branch": "release"})");

    md::DiagnosticPaths paths;
    paths.gta_dir = gta_dir;
    paths.settings_xml = settings_file;
    paths.multiplayer_dir = mp_dir;

    auto res = md::run_path_integrity_checks(paths);
    EXPECT(res.majestic_json.exists);
    EXPECT(res.majestic_json.valid_json);
    EXPECT(res.majestic_json.cef_hardware_acceleration.has_value());
    EXPECT(*res.majestic_json.cef_hardware_acceleration == true);
    EXPECT(find_by_id(res.findings, "PATH_GTA_OK") != nullptr);
    EXPECT(find_by_id(res.findings, "PATH_MAJESTIC_JSON_OK") != nullptr);
    EXPECT(find_by_id(res.findings, "MAJESTIC_CEF_HWACCEL_ENABLED") != nullptr);

    // Case 2: Corrupted majestic.json + GTA5_Enhanced.exe only + Cyrillic path
    const auto cyr_root = tmp.root / md::utf8_to_path("Игры_GTA#1");
    const auto enhanced_dir = cyr_root / L"GTAV_Enhanced";
    const auto broken_mp = cyr_root / L"Multiplayer";
    write_fixture(enhanced_dir / L"GTA5_Enhanced.exe", "MZ");
    write_fixture(broken_mp / L"majestic.json", R"({"cefUseHardwareAcceleration": true, BROKEN})");

    md::DiagnosticPaths bad_paths;
    bad_paths.gta_dir = enhanced_dir;
    bad_paths.settings_xml = cyr_root / L"missing_settings.xml";
    bad_paths.multiplayer_dir = broken_mp;

    auto bad_res = md::run_path_integrity_checks(bad_paths);
    EXPECT(!bad_res.majestic_json.valid_json);
    const auto* f_enh = find_by_id(bad_res.findings, "PATH_GTA_ENHANCED_ONLY");
    EXPECT(f_enh != nullptr && f_enh->severity == md::Severity::Error);
    const auto* f_json = find_by_id(bad_res.findings, "PATH_MAJESTIC_JSON_INVALID");
    EXPECT(f_json != nullptr && f_json->severity == md::Severity::Error);
    const auto* f_cyr = find_by_id(bad_res.findings, "PATH_NON_ASCII_OR_SPECIAL");
    EXPECT(f_cyr != nullptr && f_cyr->severity == md::Severity::Warning);

    // Case 3: Fallback "Game path:" extraction from latest client_*.log
    const auto logs_dir = mp_dir / L"logs";
    write_fixture(logs_dir / L"client_2026-11-01_10-00-00.log", "[INFO] Game path: C:\\Old\\GTAV\n");
    write_fixture(logs_dir / L"client_2026-11-28_12-00-00.log", "[INFO] Game path: D:\\Games\\Grand Theft Auto V\n");
    const auto newer_time = std::filesystem::file_time_type::clock::now() + std::chrono::seconds(10);
    std::filesystem::last_write_time(logs_dir / L"client_2026-11-28_12-00-00.log", newer_time);

    const auto extracted = md::extract_game_path_from_client_logs(logs_dir);
    EXPECT(extracted.has_value());
    EXPECT(md::path_to_utf8(*extracted) == "D:\\Games\\Grand Theft Auto V");
}

void test_mods_and_upscaler_module() {
    TempDirGuard tmp(L"Mods");
    const auto gta_dir = tmp.root / L"GTAV";
    const auto mp_dir = tmp.root / L"Multiplayer";
    const auto gfx_dir = mp_dir / L"mods" / L"graphics";

    // Dual DLLs in BOTH paths + ENB + ScriptHookV/ASI + Majestic_Upscaler missing DLSS/FSR
    write_fixture(gfx_dir / L"dxgi.dll", "fake");
    write_fixture(gfx_dir / L"d3d11.dll", "fake");
    write_fixture(gfx_dir / L"Majestic_Upscaler.addon64", "fake");
    write_fixture(gfx_dir / L"Majestic_Upscaler.ini", "[Upscaler]\nEnabled=1\n");
    write_fixture(gfx_dir / L"CustomHelper.addon64", "fake");

    write_fixture(gta_dir / L"GTA5.exe", "MZ");
    write_fixture(gta_dir / L"dxgi.dll", "fake");
    write_fixture(gta_dir / L"enbseries.ini", "[GLOBAL]\nUseEffect=true\n");
    write_fixture(gta_dir / L"ScriptHookV.dll", "fake");
    write_fixture(gta_dir / L"dinput8.dll", "fake");
    write_fixture(gta_dir / L"Menyoo.asi", "fake");

    md::DiagnosticPaths paths;
    paths.gta_dir = gta_dir;
    paths.multiplayer_dir = mp_dir;

    md::GpuInfo rtx_gpu;
    rtx_gpu.detected = true;
    rtx_gpu.name = "NVIDIA GeForce RTX 4070";
    rtx_gpu.vendor_id = 0x10DEu;
    rtx_gpu.is_nvidia = true;
    rtx_gpu.is_nvidia_rtx = true;
    rtx_gpu.dedicated_vram_bytes = 12ull * 1024ull * 1024ull * 1024ull;

    const auto res = md::run_mods_checks(paths, rtx_gpu);
    EXPECT(res.has_any_majestic_upscaler);
    EXPECT(res.has_any_reshade);

    const auto* f_dual = find_by_id(res.findings, "MODS_DUAL_DXGI_D3D11");
    EXPECT(f_dual != nullptr && f_dual->severity == md::Severity::Error);

    const auto* f_dup_both = find_by_id(res.findings, "MODS_DUPLICATE_PROXY_BOTH_PATHS");
    EXPECT(f_dup_both != nullptr && f_dup_both->severity == md::Severity::Error);

    const auto* f_enb = find_by_id(res.findings, "MODS_ENB_RESHADE_CONFLICT");
    EXPECT(f_enb != nullptr && f_enb->severity == md::Severity::Error);

    const auto* f_sp = find_by_id(res.findings, "MODS_SINGLEPLAYER_LEFTOVERS");
    EXPECT(f_sp != nullptr && f_sp->severity == md::Severity::Warning);
    if (f_sp != nullptr) {
        EXPECT(f_sp->details.en.find("ScriptHookV.dll") != std::string::npos);
        EXPECT(f_sp->details.en.find("Menyoo.asi") != std::string::npos);
    }

    const auto* f_addons = find_by_id(res.findings, "MODS_ADDON64_LIST");
    EXPECT(f_addons != nullptr);
    if (f_addons != nullptr) {
        EXPECT(f_addons->details.en.find("Majestic_Upscaler.addon64") != std::string::npos);
        EXPECT(f_addons->details.en.find("CustomHelper.addon64") != std::string::npos);
    }

    const auto* f_dlss = find_by_id(res.findings, "MODS_UPSCALER_DLSS_MISSING");
    EXPECT(f_dlss != nullptr && f_dlss->severity == md::Severity::Warning);

    const auto* f_fsr = find_by_id(res.findings, "MODS_UPSCALER_FSR_MISSING");
    EXPECT(f_fsr != nullptr && f_fsr->severity == md::Severity::Warning);

    // Add DLSS + FSR libraries and verify MODS_UPSCALER_READY appears
    write_fixture(gfx_dir / L"DLSS" / L"nvngx_dlss.dll", "fake");
    write_fixture(gfx_dir / L"FSR" / L"amd_fidelityfx_dx12.dll", "fake");
    const auto res2 = md::run_mods_checks(paths, rtx_gpu);
    EXPECT(find_by_id(res2.findings, "MODS_UPSCALER_DLSS_MISSING") == nullptr);
    EXPECT(find_by_id(res2.findings, "MODS_UPSCALER_FSR_MISSING") == nullptr);
    EXPECT(find_by_id(res2.findings, "MODS_UPSCALER_READY") != nullptr);
}

void test_settings_xml_module() {
    TempDirGuard tmp(L"Settings");
    const auto xml_path = tmp.root / L"settings.xml";

    write_fixture(xml_path, R"(<?xml version="1.0" encoding="UTF-8"?>
<Settings>
  <graphics>
    <DX_Version value="0" />
    <MSAA value="4" />
    <PostFX value="3" />
    <FrameScalingMode value="2" />
    <TextureQuality value="2" />
    <GrassQuality value="3" />
  </graphics>
  <video>
    <ScreenWidth value="1920" />
    <ScreenHeight value="1080" />
    <Windowed value="2" />
  </video>
</Settings>
)");

    md::GpuInfo low_vram_gpu;
    low_vram_gpu.detected = true;
    low_vram_gpu.name = "NVIDIA GeForce GTX 1650";
    low_vram_gpu.dedicated_vram_bytes = 4ull * 1024ull * 1024ull * 1024ull;

    // Without upscaler: DX_Version=0 is Error, MSAA=4 is Warning
    const auto res_no_up = md::run_settings_checks(xml_path, false, low_vram_gpu);
    EXPECT(res_no_up.summary.loaded);
    EXPECT(res_no_up.summary.dx_version == 0);
    EXPECT(res_no_up.summary.msaa == 4);
    EXPECT(res_no_up.summary.frame_scaling_mode == 2);
    EXPECT(res_no_up.summary.frame_scaling_factor.has_value());
    EXPECT(*res_no_up.summary.frame_scaling_factor > 0.66 && *res_no_up.summary.frame_scaling_factor < 0.67);

    const auto* f_dx = find_by_id(res_no_up.findings, "SETTINGS_DX_VERSION_INVALID");
    EXPECT(f_dx != nullptr && f_dx->severity == md::Severity::Error);

    const auto* f_msaa_warn = find_by_id(res_no_up.findings, "SETTINGS_MSAA_ENABLED");
    EXPECT(f_msaa_warn != nullptr && f_msaa_warn->severity == md::Severity::Warning);

    const auto* f_fsm = find_by_id(res_no_up.findings, "SETTINGS_FRAME_SCALING_INFO");
    EXPECT(f_fsm != nullptr);
    if (f_fsm != nullptr) {
        EXPECT(f_fsm->details.en.find("0.667x") != std::string::npos);
        EXPECT(f_fsm->details.en.find("1281x720") != std::string::npos ||
               f_fsm->details.en.find("1280x720") != std::string::npos);
    }

    EXPECT(find_by_id(res_no_up.findings, "SETTINGS_POSTFX_ULTRA") != nullptr);
    EXPECT(find_by_id(res_no_up.findings, "SETTINGS_TEXTURES_LOW_VRAM") != nullptr);
    EXPECT(find_by_id(res_no_up.findings, "SETTINGS_GRASS_HIGH") != nullptr);

    // With Majestic Upscaler: MSAA=4 must escalate to Error!
    const auto res_with_up = md::run_settings_checks(xml_path, true, low_vram_gpu);
    const auto* f_msaa_err = find_by_id(res_with_up.findings, "SETTINGS_MSAA_WITH_UPSCALER");
    EXPECT(f_msaa_err != nullptr && f_msaa_err->severity == md::Severity::Error);
}

void test_logs_and_crashdumps_module() {
    // 1. Direct unit test of .dmp filename parser
    const auto parsed = md::parse_crashdump_filename(
        "majestic_release_1.4.2_steam_0x3016508_2026-11-28_14-32-10.dmp");
    EXPECT(parsed.has_value());
    EXPECT(parsed->branch == "release");
    EXPECT(parsed->version == "1.4.2");
    EXPECT(parsed->platform == "steam");
    EXPECT(parsed->hex_address == "0x3016508");
    EXPECT(parsed->timestamp == "2026-11-28_14-32-10");
    EXPECT(!md::parse_crashdump_filename("archive.zip").has_value());

    // 2. Full synthetic log tree
    TempDirGuard tmp(L"Logs");
    const auto gta_dir = tmp.root / L"GTAV";
    const auto mp_dir = tmp.root / L"Multiplayer";
    const auto gfx_dir = mp_dir / L"mods" / L"graphics";
    const auto logs_dir = mp_dir / L"logs";
    const auto dumps_dir = mp_dir / L"crashdumps";

    // ReShade.log without add-on support + postfx.fxc + MSAA + DLSS error
    write_fixture(gfx_dir / L"ReShade.log",
        "14:00:01.000 | INFO  | Initializing crosire's ReShade version '6.3.3.1920' (64-bit)\n"
        "14:00:01.200 | WARN  | High network activity discovered, add-ons are disabled.\n"
        "14:00:01.300 | ERROR | Failed to load add-on 'Majestic_Upscaler.addon64' (error code 126)\n"
        "14:00:01.400 | WARN  | postfx.fxc shader signature mismatch\n"
        "14:00:01.500 | WARN  | MSAA is enabled and incompatible with depth buffer\n"
        "14:00:01.600 | ERROR | DLSS initialization failed: nvngx_dlss.dll missing\n");

    // latest_crashdump.log
    write_fixture(logs_dir / L"latest_crashdump.log",
        "Crash summary:\n"
        "Exception code: 0xc0000005 at 0x3016508\n"
        "Fatal error: ERR_GFX_D3D_INIT\n"
        "DXGI_ERROR_DEVICE_REMOVED (DEVICE_HUNG)\n");

    // majestic-patcher.log
    write_fixture(logs_dir / L"majestic-patcher.log",
        "[2026-11-28 14:01:00] ERROR: Failed to verify package hash\n");

    // cef.log (> 0 bytes)
    write_fixture(logs_dir / L"cef.log",
        "[1128/140200.123:ERROR:gpu_process_host.cc(991)] GPU process exited unexpectedly: exit_code=-1073741819\n");

    // client_*.log (older + newer, verifying newest is picked)
    write_fixture(logs_dir / L"client_2026-11-20_10-00-00.log", "[INFO] Clean older session\n");
    write_fixture(logs_dir / L"client_2026-11-28_14-05-00.log",
        "[INFO] Game path: C:\\Games\\GTAV\n"
        "[ERROR] ERR_MEM_EMBEDDEDALLOC_ALLOC failed\n"
        "[ERROR] Rpf version 14 differs from expected 13\n"
        "[ERROR] Failed to load stream_g9ec.rpf (corrupt archive)\n"
        "[WARN] Invalid vehicle wheel drawable index 42\n");
    const auto t_new = std::filesystem::file_time_type::clock::now() + std::chrono::seconds(10);
    std::filesystem::last_write_time(logs_dir / L"client_2026-11-28_14-05-00.log", t_new);

    // service_*.log
    write_fixture(logs_dir / L"service_2026-11-28_14-05-01.log",
        "[ERROR] MAJESTIC: Failed to inject DLL into GTA5.exe\n");

    // crashdumps (*.dmp + *.zip; binary contents must NEVER be read)
    write_fixture(dumps_dir / L"majestic_release_1.4.0_epic_0x111111_2026-11-20_10-00-00.dmp", "\x00\x01\x02BINARY");
    write_fixture(dumps_dir / L"majestic_release_1.4.2_steam_0x3016508_2026-11-28_14-32-10.dmp", "\x00\x01\x02BINARY");
    write_fixture(dumps_dir / L"majestic_backup.zip", "PK\x03\x04");
    std::filesystem::last_write_time(
        dumps_dir / L"majestic_release_1.4.2_steam_0x3016508_2026-11-28_14-32-10.dmp", t_new);

    md::DiagnosticPaths paths;
    paths.gta_dir = gta_dir;
    paths.multiplayer_dir = mp_dir;

    const auto res = md::run_logs_checks(paths);
    EXPECT(!res.summary.reshade_versions.empty());
    EXPECT(res.summary.latest_client_log_name == "client_2026-11-28_14-05-00.log");
    EXPECT(res.summary.latest_service_log_name == "service_2026-11-28_14-05-01.log");
    EXPECT(res.summary.crashdumps.total_dmp_count == 2);
    EXPECT(res.summary.crashdumps.latest.has_value());
    EXPECT(res.summary.crashdumps.latest->hex_address == "0x3016508");
    EXPECT(res.summary.crashdumps.latest->platform == "steam");

    EXPECT(find_by_id(res.findings, "LOG_RESHADE_ADDONS_DISABLED") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_RESHADE_ADDON_LOAD_ERROR") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_RESHADE_POSTFX_FXC") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_RESHADE_MSAA") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_RESHADE_UPSCALER_ERROR") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_LATEST_CRASHDUMP_SUMMARY") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_ERR_GFX_D3D_INIT") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_ERR_MEM_ALLOC") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_ACCESS_VIOLATION") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_DXGI_DEVICE_REMOVED") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_FAILED_INJECT_DLL") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_RPF_VERSION_DIFFERS") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_GEN9_G9EC") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_SIG_INVALID_VEHICLE_WHEEL") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_CEF_GPU_ERRORS") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_PATCHER_ERRORS") != nullptr);
    EXPECT(find_by_id(res.findings, "LOG_CRASHDUMPS_SUMMARY") != nullptr);
}

void test_live_regression_cases() {
    TempDirGuard tmp(L"LiveRegression");
    const auto gta_dir = tmp.root / L"GTAV";
    const auto mp_dir = tmp.root / L"Multiplayer";
    const auto gfx_dir = mp_dir / L"mods" / L"graphics";
    const auto logs_dir = mp_dir / L"logs";

    write_fixture(gta_dir / L"GTA5.exe", "MZ");

    // 1. Clean Steam Legacy client log with benign Skipping game DLC _g9ec (not whitelisted)
    write_fixture(logs_dir / L"client_2026-12-01_20-00-00.log",
        "[20:00:01] [INFO] Game path: C:\\Games\\GTAV\n"
        "[20:00:02] [INFO] Skipping game DLC: dlcpacks:/mpsum2_g9ec/ (not whitelisted)\n"
        "[20:00:02] [INFO] Skipping game DLC: dlcpacks:/mp2023_01_g9ec/ (not whitelisted)\n");

    // 2. cef.log with ONLY benign Chrome Extensions registry noise -> must NOT trigger LOG_CEF_GPU_ERRORS
    write_fixture(logs_dir / L"cef.log",
        "[1201/200003.111:ERROR:external_registry_loader_win.cc(206)] Failed to open registry key Software\\Google\\Chrome\\Extensions\n");

    // 3. ReShade.log with apostrophe in "crosire's" + version '6.7.3.2041' (64-bit) + full add-on support
    write_fixture(gfx_dir / L"ReShade.log",
        "20:00:05.010 [12345] | INFO  | Initializing crosire's ReShade version '6.7.3.2041' (64-bit) with full add-on support loaded from \"C:\\AppData\\dxgi.dll\"\n");

    // 4. latest_crashdump.log containing ONLY a canonical UUID -> Info (NOT Warning)
    write_fixture(logs_dir / L"latest_crashdump.log",
        "a8f0ea0a-af97-4a92-83b6-0d669f02ad57\n");

    md::DiagnosticPaths paths;
    paths.gta_dir = gta_dir;
    paths.multiplayer_dir = mp_dir;

    const auto res = md::run_logs_checks(paths);

    // Verify 1: No false positive LOG_SIG_GEN9_G9EC
    EXPECT(find_by_id(res.findings, "LOG_SIG_GEN9_G9EC") == nullptr);

    // Verify 2a: No false positive LOG_CEF_GPU_ERRORS on Chrome Extensions registry noise
    EXPECT(find_by_id(res.findings, "LOG_CEF_GPU_ERRORS") == nullptr);

    // Verify 3: ReShade version parsed cleanly as 6.7.3.2041 (NOT "s ReShade version ")
    const auto* f_rs = find_by_id(res.findings, "LOG_RESHADE_VERSION");
    EXPECT(f_rs != nullptr);
    if (f_rs != nullptr) {
        EXPECT(f_rs->title.en.find("v6.7.3.2041") != std::string::npos);
        EXPECT(f_rs->title.ru.find("v6.7.3.2041") != std::string::npos);
        EXPECT(f_rs->title.en.find("vs ReShade") == std::string::npos);
        EXPECT(f_rs->details.en.find("6.7.3.2041") != std::string::npos);
        EXPECT(f_rs->details.en.find("64-bit") != std::string::npos);
        EXPECT(f_rs->details.en.find("full add-on support") != std::string::npos);
    }

    // Verify 4: latest_crashdump.log pure UUID classified as Info, not Warning
    const auto* f_cd = find_by_id(res.findings, "LOG_LATEST_CRASHDUMP_SUMMARY");
    EXPECT(f_cd != nullptr);
    if (f_cd != nullptr) {
        EXPECT(f_cd->severity == md::Severity::Info);
        EXPECT(f_cd->title.ru.find("ID последнего краш-репорта") != std::string::npos);
        EXPECT(f_cd->details.en.find("a8f0ea0a-af97-4a92-83b6-0d669f02ad57") != std::string::npos);
    }

    // Verify 2b: Real GPU / DXGI error in cef.log DOES trigger LOG_CEF_GPU_ERRORS
    write_fixture(logs_dir / L"cef.log",
        "[1201/200003.111:ERROR:external_registry_loader_win.cc(206)] Failed to open registry key Software\\Google\\Chrome\\Extensions\n"
        "[1201/200004.222:ERROR:gpu_process_host.cc(991)] DXGI swap chain creation failed\n");
    const auto res_cef_err = md::run_logs_checks(paths);
    const auto* f_cef = find_by_id(res_cef_err.findings, "LOG_CEF_GPU_ERRORS");
    EXPECT(f_cef != nullptr && f_cef->severity == md::Severity::Warning);
    if (f_cef != nullptr) {
        EXPECT(f_cef->details.en.find("external_registry_loader_win.cc") == std::string::npos);
        EXPECT(f_cef->details.en.find("gpu_process_host.cc") != std::string::npos);
    }

    // Verify 3b: ReShade.log with no valid numeric version reports unknown instead of junk
    write_fixture(gfx_dir / L"ReShade.log",
        "20:00:05.010 | INFO | Initializing crosire's ReShade version 'dev-build'\n");
    const auto res_rs_unk = md::run_logs_checks(paths);
    const auto* f_rs_unk = find_by_id(res_rs_unk.findings, "LOG_RESHADE_VERSION");
    EXPECT(f_rs_unk != nullptr);
    if (f_rs_unk != nullptr) {
        EXPECT(f_rs_unk->title.ru.find("не определена") != std::string::npos);
        EXPECT(f_rs_unk->title.en.find("unknown") != std::string::npos);
    }
}

void test_system_module() {
    md::SystemInfo info;
    info.windows_version = "Windows 11 24H2 (Build 26100)";
    info.windows_build = 26100;
    info.total_ram_bytes = 8ull * 1024ull * 1024ull * 1024ull;
    info.gpu.detected = true;
    info.gpu.name = "NVIDIA GeForce RTX 3060";
    info.gpu.dedicated_vram_bytes = 12ull * 1024ull * 1024ull * 1024ull;
    info.system_drive = {"C:\\", true, 10ull * 1024ull * 1024ull * 1024ull, 500ull * 1024ull * 1024ull * 1024ull};
    info.gta_drive = {"D:\\", true, 3ull * 1024ull * 1024ull * 1024ull, 1000ull * 1024ull * 1024ull * 1024ull};
    info.same_drive = false;
    info.active_overlay_processes = {"Discord.exe", "RTSS.exe", "SpecialK64.exe"};

    const auto findings = md::evaluate_system_info(info);

    const auto* f_sys_low = find_by_id(findings, "SYS_DISK_SYSTEM_LOW");
    EXPECT(f_sys_low != nullptr && f_sys_low->severity == md::Severity::Warning);

    const auto* f_gta_crit = find_by_id(findings, "SYS_DISK_GTA_CRITICAL");
    EXPECT(f_gta_crit != nullptr && f_gta_crit->severity == md::Severity::Error);

    const auto* f_ov = find_by_id(findings, "SYS_OVERLAYS_DETECTED");
    EXPECT(f_ov != nullptr && f_ov->severity == md::Severity::Warning);

    const auto* f_disc = find_by_id(findings, "SYS_OVERLAY_DISCORD");
    EXPECT(f_disc != nullptr && f_disc->severity == md::Severity::Info);

    const auto* f_ram = find_by_id(findings, "SYS_RAM_LOW");
    EXPECT(f_ram != nullptr && f_ram->severity == md::Severity::Warning);

    // Smoke test live host probe (strictly read-only Toolhelp32 + DXGI + Disk + RAM)
    const auto live = md::probe_live_system_info(std::filesystem::current_path());
    EXPECT(live.total_ram_bytes > 0);
    EXPECT(!live.windows_version.empty());
}

void test_report_sanitizer_and_end_to_end() {
    md::SanitizerContext ctx;
    ctx.username = "AlexPlayer99";
    ctx.profile_path = "C:\\Users\\AlexPlayer99";
    md::ReportSanitizer sanitizer(ctx);

    const std::string raw =
        "Profile: C:\\Users\\AlexPlayer99\\Documents\\Rockstar Games\\GTA V\\settings.xml\n"
        "AltPath: C:/Users/AlexPlayer99/AppData/Roaming/majestic-launcher/Multiplayer\n"
        "OtherUser: D:\\Users\\SecretAccount\\Desktop\\log.txt\n"
        "User mention: AlexPlayer99 logged in from 185.71.66.12:22005 (LAN 192.168.1.45)\n"
        "Version info: v1.0.0.0 | GTA 1.0.3411.0 | ReShade version 6.3.3.1\n"
        "Crash exception: 0xc0000005 at 0x3016508 (code 0x887A0005) ERR_MEM_EMBEDDEDALLOC_ALLOC\n"
        "HexToken: a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4\n"
        "Base64Token: dGhpcyBpcyBhIHNlY3JldCBiYXNlNjQgdG9rZW4xMjM0NTY=\n"
        "Auth header: token=eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIn0.SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c\n";

    const std::string clean = sanitizer.sanitize(raw);

    // Must redact username, profile paths, other user paths, IPv4 addresses, and long hex/base64/JWT tokens
    EXPECT(clean.find("AlexPlayer99") == std::string::npos);
    EXPECT(clean.find("SecretAccount") == std::string::npos);
    EXPECT(clean.find("C:\\Users\\<USER>\\Documents") != std::string::npos);
    EXPECT(clean.find("C:/Users/<USER>/AppData") != std::string::npos);
    EXPECT(clean.find("D:\\Users\\<USER>\\Desktop") != std::string::npos);
    EXPECT(clean.find("185.71.66.12") == std::string::npos);
    EXPECT(clean.find("192.168.1.45") == std::string::npos);
    EXPECT(clean.find("<IP>:22005") != std::string::npos);
    EXPECT(clean.find("a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4") == std::string::npos);
    EXPECT(clean.find("dGhpcyBpcyBhIHNlY3JldCBiYXNlNjQgdG9rZW4xMjM0NTY=") == std::string::npos);
    EXPECT(clean.find("eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9") == std::string::npos);
    EXPECT(clean.find("<REDACTED_TOKEN>") != std::string::npos);

    // Must PRESERVE short hex error codes, crashdump addresses, error constants, and version numbers!
    EXPECT(clean.find("0xc0000005") != std::string::npos);
    EXPECT(clean.find("0x3016508") != std::string::npos);
    EXPECT(clean.find("0x887A0005") != std::string::npos);
    EXPECT(clean.find("ERR_MEM_EMBEDDEDALLOC_ALLOC") != std::string::npos);
    EXPECT(clean.find("v1.0.0.0") != std::string::npos);
    EXPECT(clean.find("1.0.3411.0") != std::string::npos);
    EXPECT(clean.find("6.3.3.1") != std::string::npos);

    // End-to-end DiagnosticEngine + Markdown formatter check
    TempDirGuard tmp(L"E2E");
    md::DiagnosticPaths paths;
    paths.gta_dir = tmp.root / L"GTAV";
    paths.settings_xml = tmp.root / L"settings.xml";
    paths.multiplayer_dir = tmp.root / L"Multiplayer";
    write_fixture(paths.gta_dir / L"GTA5.exe", "MZ");
    write_fixture(paths.settings_xml, "<Settings><graphics><DX_Version value=\"2\"/><MSAA value=\"0\"/></graphics></Settings>");
    write_fixture(paths.multiplayer_dir / L"majestic.json", R"({"cefUseHardwareAcceleration": false})");
    write_fixture(paths.multiplayer_dir / L"logs" / L"latest_crashdump.log",
        "User AlexPlayer99 hit 0xc0000005 at 0x3016508 from 10.20.30.40\n");

    md::DiagnosticOptions opts;
    md::SystemInfo mock_sys;
    mock_sys.windows_version = "Windows 11 24H2 (Build 26100)";
    mock_sys.total_ram_bytes = 32ull * 1024ull * 1024ull * 1024ull;
    mock_sys.gpu.detected = true;
    mock_sys.gpu.name = "NVIDIA GeForce RTX 4080";
    mock_sys.gpu.is_nvidia = true;
    mock_sys.gpu.is_nvidia_rtx = true;
    mock_sys.gpu.dedicated_vram_bytes = 16ull * 1024ull * 1024ull * 1024ull;
    mock_sys.system_drive = {"C:\\", true, 120ull * 1024ull * 1024ull * 1024ull, 500ull * 1024ull * 1024ull * 1024ull};
    mock_sys.same_drive = true;
    opts.override_system_info = mock_sys;

    const auto report = md::run_full_diagnostics(paths, opts);
    const std::string md_ru = md::format_diagnostic_report_markdown(report, md::Language::Ru, sanitizer);
    const std::string md_en = md::format_diagnostic_report_markdown(report, md::Language::En, sanitizer);

    EXPECT(md_ru.find("Majestic Doctor") != std::string::npos);
    EXPECT(md_ru.find("AlexPlayer99") == std::string::npos);
    EXPECT(md_ru.find("10.20.30.40") == std::string::npos);
    EXPECT(md_ru.find("0xc0000005") != std::string::npos);
    EXPECT(md_ru.find("0x3016508") != std::string::npos);
    EXPECT(md_en.find("Diagnostic Report") != std::string::npos);
    EXPECT(md_en.find("0xc0000005") != std::string::npos);
}

} // namespace

int main() {
    test_json_and_paths_module();
    test_mods_and_upscaler_module();
    test_settings_xml_module();
    test_logs_and_crashdumps_module();
    test_live_regression_cases();
    test_system_module();
    test_report_sanitizer_and_end_to_end();

    if (g_failures == 0) {
        std::cout << "All Majestic Doctor core tests passed.\n";
        return 0;
    }
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
}
