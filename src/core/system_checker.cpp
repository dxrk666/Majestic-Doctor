#include "core/system_checker.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>
#include <TlHelp32.h>
#include <dxgi.h>

#include <algorithm>
#include <array>
#include <set>
#include <string>

namespace md {

namespace {

GpuInfo probe_gpu_dxgi() {
    GpuInfo best;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) ||
        factory == nullptr) {
        return best;
    }

    for (UINT idx = 0; ; ++idx) {
        IDXGIAdapter1* adapter = nullptr;
        const HRESULT hr = factory->EnumAdapters1(idx, &adapter);
        if (hr == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        if (FAILED(hr) || adapter == nullptr) {
            continue;
        }

        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            const bool is_software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            if (!is_software) {
                const std::uint64_t vram = static_cast<std::uint64_t>(desc.DedicatedVideoMemory);
                if (!best.detected || vram > best.dedicated_vram_bytes) {
                    best.detected = true;
                    best.name = wide_to_utf8(desc.Description);
                    best.vendor_id = desc.VendorId;
                    best.dedicated_vram_bytes = vram;
                    best.is_nvidia = (desc.VendorId == 0x10DEu) || icontains_ascii(best.name, "nvidia");
                    best.is_nvidia_rtx = best.is_nvidia && icontains_ascii(best.name, "rtx");
                    best.is_amd = (desc.VendorId == 0x1002u) || icontains_ascii(best.name, "amd") ||
                                  icontains_ascii(best.name, "radeon");
                    best.is_intel = (desc.VendorId == 0x8086u) || icontains_ascii(best.name, "intel");
                }
            }
        }
        adapter->Release();
    }

    factory->Release();
    return best;
}

std::string read_reg_str(HKEY hkey, const wchar_t* name) {
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(hkey, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
        type != REG_SZ || bytes == 0) {
        return {};
    }
    std::wstring buf(static_cast<std::size_t>(bytes / sizeof(wchar_t)) + 2u, L'\0');
    DWORD read_bytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    if (RegQueryValueExW(hkey, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &read_bytes) != ERROR_SUCCESS) {
        return {};
    }
    const std::size_t nul = buf.find(L'\0');
    if (nul != std::wstring::npos) {
        buf.resize(nul);
    }
    return wide_to_utf8(buf);
}

DWORD read_reg_dword(HKEY hkey, const wchar_t* name) {
    DWORD type = 0;
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    if (RegQueryValueExW(hkey, name, nullptr, &type, reinterpret_cast<LPBYTE>(&value), &bytes) == ERROR_SUCCESS &&
        type == REG_DWORD) {
        return value;
    }
    return 0;
}

void probe_windows_version(SystemInfo& out) {
    HKEY hkey = nullptr;
    if (RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
            0,
            KEY_READ,
            &hkey) != ERROR_SUCCESS || hkey == nullptr) {
        out.windows_version = "Windows (unknown build)";
        return;
    }

    std::string product = read_reg_str(hkey, L"ProductName");
    const std::string display_ver = read_reg_str(hkey, L"DisplayVersion");
    const std::string build_str = read_reg_str(hkey, L"CurrentBuildNumber");
    const DWORD ubr = read_reg_dword(hkey, L"UBR");
    RegCloseKey(hkey);

    std::uint32_t build_num = 0;
    if (!build_str.empty()) {
        try {
            build_num = static_cast<std::uint32_t>(std::stoul(build_str));
        } catch (...) {
            build_num = 0;
        }
    }
    out.windows_build = build_num;

    // Windows 11 reports "Windows 10 ..." in ProductName registry value even on build >= 22000.
    if (build_num >= 22000u) {
        const std::size_t pos = product.find("Windows 10");
        if (pos != std::string::npos) {
            product.replace(pos, 10, "Windows 11");
        }
    }
    if (product.empty()) {
        product = (build_num >= 22000u) ? "Windows 11" : "Windows 10";
    }

    std::string full = product;
    if (!display_ver.empty()) {
        full += " " + display_ver;
    }
    if (build_num > 0) {
        full += " (Build " + std::to_string(build_num);
        if (ubr > 0) {
            full += "." + std::to_string(ubr);
        }
        full += ")";
    }
    out.windows_version = std::move(full);
}

DiskSpaceInfo probe_disk_space(const std::wstring& root_path) {
    DiskSpaceInfo info;
    if (root_path.empty()) {
        return info;
    }
    info.drive_label = wide_to_utf8(root_path);
    ULARGE_INTEGER avail{};
    ULARGE_INTEGER total{};
    ULARGE_INTEGER free_bytes{};
    if (GetDiskFreeSpaceExW(root_path.c_str(), &avail, &total, &free_bytes) != 0) {
        info.available = true;
        info.free_bytes = static_cast<std::uint64_t>(avail.QuadPart);
        info.total_bytes = static_cast<std::uint64_t>(total.QuadPart);
    }
    return info;
}

std::wstring extract_drive_root(const std::filesystem::path& p) {
    const auto root = p.root_path();
    if (!root.empty()) {
        return root.wstring();
    }
    return {};
}

bool is_monitored_overlay_process(std::string_view exe_name) noexcept {
    return iequals_ascii(exe_name, "RTSS.exe") ||
           iequals_ascii(exe_name, "MSIAfterburner.exe") ||
           iequals_ascii(exe_name, "Overwolf.exe") ||
           iequals_ascii(exe_name, "Medal.exe") ||
           istarts_with_ascii(exe_name, "SpecialK") ||
           iequals_ascii(exe_name, "Discord.exe");
}

// STRICT SECURITY CONTRACT: uses ONLY CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
// to read process image filenames. NEVER calls OpenProcess or ReadProcessMemory.
std::vector<std::string> probe_active_overlay_processes() {
    std::vector<std::string> found;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE || snap == nullptr) {
        return found;
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    std::set<std::string> seen_lower;

    if (Process32FirstW(snap, &pe) != 0) {
        do {
            const std::string name = wide_to_utf8(pe.szExeFile);
            if (is_monitored_overlay_process(name)) {
                const std::string key = to_lower_ascii(name);
                if (seen_lower.insert(key).second) {
                    found.push_back(name);
                }
            }
        } while (Process32NextW(snap, &pe) != 0);
    }

    CloseHandle(snap);
    std::sort(found.begin(), found.end());
    return found;
}

void evaluate_disk(
    const DiskSpaceInfo& disk,
    const std::string& id_prefix,
    const std::string& role_ru,
    const std::string& role_en,
    std::vector<Finding>& findings) {
    if (!disk.available) {
        return;
    }
    constexpr std::uint64_t k5GB = 5ull * 1024ull * 1024ull * 1024ull;
    constexpr std::uint64_t k15GB = 15ull * 1024ull * 1024ull * 1024ull;

    const std::string free_str = format_bytes_gb(disk.free_bytes);
    const std::string total_str = format_bytes_gb(disk.total_bytes);

    if (disk.free_bytes < k5GB) {
        findings.push_back(Finding{
            id_prefix + "_CRITICAL",
            Category::System,
            Severity::Error,
            {"Критически мало места на диске " + disk.drive_label + " (" + free_str + ")",
             "Critically low free space on drive " + disk.drive_label + " (" + free_str + ")"},
            {"На " + role_ru + " (" + disk.drive_label + ") осталось менее 5 ГБ: свободно " + free_str + " из " + total_str + ".",
             "Less than 5 GB remaining on " + role_en + " (" + disk.drive_label + "): " + free_str + " free of " + total_str + "."},
            {"Освободите минимум 15-20 ГБ на диске " + disk.drive_label + " для файла подкачки, кэша шейдеров и обновлений Majestic RP.",
             "Free up at least 15-20 GB on drive " + disk.drive_label + " for the Windows pagefile, shader cache, and Majestic RP updates."}
        });
    } else if (disk.free_bytes < k15GB) {
        findings.push_back(Finding{
            id_prefix + "_LOW",
            Category::System,
            Severity::Warning,
            {"Мало свободного места на диске " + disk.drive_label + " (" + free_str + ")",
             "Low free disk space on drive " + disk.drive_label + " (" + free_str + ")"},
            {"На " + role_ru + " (" + disk.drive_label + ") осталось менее 15 ГБ: свободно " + free_str + " из " + total_str + ".",
             "Less than 15 GB free on " + role_en + " (" + disk.drive_label + "): " + free_str + " free of " + total_str + "."},
            {"Рекомендуется освободить минимум 15-20 ГБ на диске " + disk.drive_label + ", чтобы избежать сбоев файла подкачки и обновлений кэша.",
             "Free at least 15-20 GB on drive " + disk.drive_label + " to prevent pagefile and cache update failures."}
        });
    } else {
        findings.push_back(Finding{
            id_prefix + "_OK",
            Category::System,
            Severity::Ok,
            {"Свободное место на диске " + disk.drive_label + " в норме (" + free_str + ")",
             "Drive " + disk.drive_label + " free space is healthy (" + free_str + ")"},
            {"На " + role_ru + " (" + disk.drive_label + ") свободно " + free_str + " из " + total_str + ".",
             "On " + role_en + " (" + disk.drive_label + "): " + free_str + " free of " + total_str + "."},
            {"Действий не требуется.", "No action required."}
        });
    }
}

} // namespace

SystemInfo probe_live_system_info(const std::filesystem::path& gta_dir) {
    SystemInfo info;
    info.gpu = probe_gpu_dxgi();

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem) != 0) {
        info.total_ram_bytes = static_cast<std::uint64_t>(mem.ullTotalPhys);
    }

    probe_windows_version(info);

    // System drive (typically C:\)
    std::wstring sys_root = L"C:\\";
    std::array<wchar_t, MAX_PATH> win_dir{};
    const UINT win_len = GetSystemWindowsDirectoryW(win_dir.data(), static_cast<UINT>(win_dir.size()));
    if (win_len >= 3 && win_dir[1] == L':') {
        sys_root = std::wstring(win_dir.data(), 2) + L"\\";
    }
    info.system_drive = probe_disk_space(sys_root);

    std::wstring gta_root = extract_drive_root(gta_dir);
    if (!gta_root.empty() && !iequals_ascii(wide_to_utf8(gta_root), wide_to_utf8(sys_root))) {
        info.same_drive = false;
        info.gta_drive = probe_disk_space(gta_root);
    } else {
        info.same_drive = true;
        info.gta_drive = info.system_drive;
    }

    info.active_overlay_processes = probe_active_overlay_processes();
    return info;
}

std::vector<Finding> evaluate_system_info(const SystemInfo& info) {
    std::vector<Finding> findings;

    // 1. Hardware & OS summary
    std::string hw_ru = "ОС: " + (info.windows_version.empty() ? std::string("Неизвестно") : info.windows_version);
    std::string hw_en = "OS: " + (info.windows_version.empty() ? std::string("Unknown") : info.windows_version);
    if (info.gpu.detected) {
        hw_ru += "\nВидеокарта: " + info.gpu.name + " (VRAM: " + format_bytes_gb(info.gpu.dedicated_vram_bytes) + ")";
        hw_en += "\nGPU: " + info.gpu.name + " (VRAM: " + format_bytes_gb(info.gpu.dedicated_vram_bytes) + ")";
    }
    if (info.total_ram_bytes > 0) {
        hw_ru += "\nОЗУ: " + format_bytes_gb(info.total_ram_bytes);
        hw_en += "\nRAM: " + format_bytes_gb(info.total_ram_bytes);
    }
    findings.push_back(Finding{
        "SYS_HARDWARE_SUMMARY",
        Category::System,
        Severity::Info,
        {"Конфигурация системы (GPU / ОЗУ / Windows)", "System configuration (GPU / RAM / Windows)"},
        {hw_ru, hw_en},
        {"Убедитесь, что установлены актуальные драйверы видеокарты и обновления Windows.",
         "Keep GPU drivers and Windows updates up to date."}
    });

    // RAM threshold check
    constexpr std::uint64_t k12GB = 12ull * 1024ull * 1024ull * 1024ull;
    if (info.total_ram_bytes > 0 && info.total_ram_bytes < k12GB) {
        findings.push_back(Finding{
            "SYS_RAM_LOW",
            Category::System,
            Severity::Warning,
            {"Небольшой объём оперативной памяти (" + format_bytes_gb(info.total_ram_bytes) + ")",
             "Limited system RAM (" + format_bytes_gb(info.total_ram_bytes) + ")"},
            {"Установлено " + format_bytes_gb(info.total_ram_bytes) + " ОЗУ. Для стабильной игры в Majestic RP с кастомным контентом рекомендуется 16 ГБ и более.",
             "Detected " + format_bytes_gb(info.total_ram_bytes) + " RAM. 16 GB or more is recommended for stable Majestic RP gameplay."},
            {"Закрывайте браузер и фоновые приложения перед входом на сервер и убедитесь, что включён файл подкачки Windows.",
             "Close browsers and background apps before playing and ensure the Windows Pagefile is enabled."}
        });
    }

    // 2. Disk space checks (C: and GTA V drive)
    evaluate_disk(
        info.system_drive,
        "SYS_DISK_SYSTEM",
        "системном диске",
        "system drive",
        findings);

    if (!info.same_drive && info.gta_drive.available) {
        evaluate_disk(
            info.gta_drive,
            "SYS_DISK_GTA",
            "диске с GTA V",
            "GTA V drive",
            findings);
    }

    // 3. Active overlay processes check
    std::vector<std::string> heavy_overlays;
    bool has_discord = false;
    for (const auto& proc : info.active_overlay_processes) {
        if (iequals_ascii(proc, "Discord.exe")) {
            has_discord = true;
        } else {
            heavy_overlays.push_back(proc);
        }
    }

    if (!heavy_overlays.empty()) {
        std::string list;
        for (std::size_t i = 0; i < heavy_overlays.size(); ++i) {
            if (i > 0) {
                list += ", ";
            }
            list += heavy_overlays[i];
        }
        findings.push_back(Finding{
            "SYS_OVERLAYS_DETECTED",
            Category::System,
            Severity::Warning,
            {"Обнаружены активные оверлеи / хуки (" + list + ")",
             "Active overlay / hook processes detected (" + list + ")"},
            {"В системе запущены программы, внедряющие графические оверлеи: " + list +
                 ". Они часто конфликтуют с DirectX, ReShade, Majestic Upscaler и alt:V.",
             "Processes known to inject graphics overlays are running: " + list +
                 ". They frequently conflict with DirectX, ReShade, Majestic Upscaler, and alt:V."},
            {"1. Полностью закройте указанные программы (или добавьте GTA5.exe и Majestic Launcher в исключения RTSS / SpecialK / Overwolf).\n"
             "2. Проверьте стабильность запуска игры без оверлеев.",
             "1. Exit these tools completely (or add GTA5.exe and Majestic Launcher to exclusions in RTSS / SpecialK / Overwolf).\n"
             "2. Retest game launch stability without active overlays."}
        });
    }

    if (has_discord) {
        findings.push_back(Finding{
            "SYS_OVERLAY_DISCORD",
            Category::System,
            Severity::Info,
            {"Запущен Discord (проверьте игровой оверлей)",
             "Discord is running (check In-Game Overlay)"},
            {"Обнаружен процесс Discord.exe. Встроенный игровой оверлей Discord может вызывать вылеты DirectX, чёрный экран или конфликты с ReShade.",
             "Discord.exe is running. Discord's built-in In-Game Overlay can occasionally trigger DirectX crashes, black screens, or ReShade conflicts."},
            {"При вылетах или проблемах с вводом откройте Настройки Discord -> Игровой оверлей и отключите его для GTA V / Majestic.",
             "If you experience crashes or input issues, open Discord Settings -> Game Overlay and disable it for GTA V / Majestic."}
        });
    }

    if (heavy_overlays.empty() && !has_discord) {
        findings.push_back(Finding{
            "SYS_OVERLAYS_CLEAN",
            Category::System,
            Severity::Ok,
            {"Конфликтующие оверлеи не обнаружены", "No conflicting overlay processes detected"},
            {"Активные процессы RTSS, MSI Afterburner, Overwolf, Medal, SpecialK и Discord не обнаружены.",
             "No active RTSS, MSI Afterburner, Overwolf, Medal, SpecialK, or Discord processes detected."},
            {"Действий не требуется.", "No action required."}
        });
    }

    return findings;
}

} // namespace md
