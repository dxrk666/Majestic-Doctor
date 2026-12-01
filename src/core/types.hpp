#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace md {

enum class Severity {
    Error = 0,
    Warning = 1,
    Info = 2,
    Ok = 3
};

enum class Category {
    Paths = 0,
    Mods = 1,
    Settings = 2,
    Logs = 3,
    System = 4
};

enum class Language {
    Ru = 0,
    En = 1
};

struct LocalizedText {
    std::string ru;
    std::string en;

    [[nodiscard]] const std::string& get(Language lang) const noexcept {
        return lang == Language::Ru ? ru : en;
    }
};

struct Finding {
    std::string id;
    Category category = Category::Paths;
    Severity severity = Severity::Info;
    LocalizedText title;
    LocalizedText details;
    LocalizedText fix_steps;
};

struct DiagnosticPaths {
    std::filesystem::path gta_dir;
    std::filesystem::path settings_xml;
    std::filesystem::path multiplayer_dir;
    std::string gta_discovery_source;
};

struct CrashDumpRecord {
    std::string filename;
    std::string branch;
    std::string version;
    std::string platform;
    std::string hex_address;
    std::string timestamp;
    std::int64_t sort_key = 0;
};

struct CrashDumpSummary {
    std::size_t total_dmp_count = 0;
    std::optional<CrashDumpRecord> latest;
};

struct GpuInfo {
    std::string name;
    std::uint32_t vendor_id = 0;
    std::uint64_t dedicated_vram_bytes = 0;
    bool is_nvidia = false;
    bool is_nvidia_rtx = false;
    bool is_amd = false;
    bool is_intel = false;
    bool detected = false;
};

struct DiskSpaceInfo {
    std::string drive_label;
    bool available = false;
    std::uint64_t free_bytes = 0;
    std::uint64_t total_bytes = 0;
};

struct SystemInfo {
    GpuInfo gpu;
    std::uint64_t total_ram_bytes = 0;
    std::string windows_version;
    std::uint32_t windows_build = 0;
    DiskSpaceInfo system_drive;
    DiskSpaceInfo gta_drive;
    bool same_drive = true;
    std::vector<std::string> active_overlay_processes;
};

struct ModLocationInfo {
    std::string label;
    std::filesystem::path directory;
    bool exists = false;
    bool has_dxgi_dll = false;
    bool has_d3d11_dll = false;
    bool has_reshade_log = false;
    bool has_reshade_ini = false;
    bool has_enb = false;
    std::vector<std::string> enb_files;
    std::vector<std::string> singleplayer_files;
    std::vector<std::string> addon64_files;
    bool has_majestic_upscaler = false;
    bool has_dlss_dll = false;
    bool has_fsr_dll = false;
    bool has_upscaler_ini = false;
    bool upscaler_ini_readable = false;
};

struct SettingsSummary {
    bool loaded = false;
    std::optional<int> dx_version;
    std::optional<int> msaa;
    std::optional<int> post_fx;
    std::optional<int> frame_scaling_mode;
    std::optional<double> frame_scaling_factor;
    std::string frame_scaling_label;
    std::optional<int> screen_width;
    std::optional<int> screen_height;
    std::optional<int> windowed;
    std::optional<int> texture_quality;
    std::optional<int> grass_quality;
};

struct MajesticJsonSummary {
    bool exists = false;
    bool valid_json = false;
    std::string parse_error;
    std::optional<bool> cef_hardware_acceleration;
    std::vector<std::pair<std::string, std::string>> flags;
};

struct LogArtifactsSummary {
    std::vector<std::string> reshade_versions;
    std::string latest_client_log_name;
    std::string latest_service_log_name;
    std::string latest_crashdump_excerpt;
    std::string cef_log_excerpt;
    CrashDumpSummary crashdumps;
};

struct DiagnosticReport {
    std::string app_version = "1.0.0";
    std::string timestamp_local;
    DiagnosticPaths paths;
    SystemInfo system;
    MajesticJsonSummary majestic_json;
    SettingsSummary settings;
    std::vector<ModLocationInfo> mod_locations;
    LogArtifactsSummary logs;
    std::vector<Finding> findings;

    [[nodiscard]] std::size_t count_severity(Severity sev) const noexcept {
        std::size_t count = 0;
        for (const auto& f : findings) {
            if (f.severity == sev) {
                ++count;
            }
        }
        return count;
    }
};

} // namespace md
