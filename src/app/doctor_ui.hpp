#pragma once

#include "core/report_sanitizer.hpp"
#include "core/types.hpp"

#include <Windows.h>
#include "imgui.h"

#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace md::ui {

enum class SeverityFilter {
    All = 0,
    Error = 1,
    Warning = 2,
    Info = 3,
    Ok = 4
};

class DoctorUi {
public:
    explicit DoctorUi(HWND hwnd, ImFont* bold_font = nullptr);
    ~DoctorUi();

    DoctorUi(const DoctorUi&) = delete;
    DoctorUi& operator=(const DoctorUi&) = delete;

    void render();

private:
    void sync_buffers_from_paths(const DiagnosticPaths& paths);
    [[nodiscard]] DiagnosticPaths build_paths_from_buffers() const;
    void start_diagnostics_async();
    void poll_async_diagnostics();
    void set_toast(std::string msg, ImVec4 color);

    void render_header();
    void render_paths_panel();
    void render_results_panel(float bottom_bar_height);
    void render_finding_card(std::size_t idx, const Finding& finding);
    void render_bottom_bar();

    HWND hwnd_ = nullptr;
    ImFont* bold_font_ = nullptr;
    Language lang_ = Language::Ru; // Default RU
    SeverityFilter filter_ = SeverityFilter::All;

    std::array<char, 1024> gta_buf_{};
    std::array<char, 1024> settings_buf_{};
    std::array<char, 1024> multiplayer_buf_{};
    std::string gta_discovery_source_;

    std::optional<DiagnosticReport> report_;
    std::vector<bool> expanded_cards_;
    ReportSanitizer sanitizer_;

    // Background worker state
    std::atomic<bool> scanning_{false};
    std::atomic<bool> result_ready_{false};
    std::mutex result_mutex_;
    std::optional<DiagnosticReport> pending_report_;
    std::thread worker_;

    // Status toast notification
    std::string toast_msg_;
    ImVec4 toast_color_{0.063f, 0.725f, 0.506f, 1.0f};
    double toast_expire_time_ = 0.0;
};

} // namespace md::ui
