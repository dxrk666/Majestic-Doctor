#include "app/doctor_ui.hpp"
#include "app/theme.hpp"
#include "app/ui_strings.hpp"
#include "app/win_dialogs.hpp"
#include "core/diagnostic_engine.hpp"
#include "core/path_discovery.hpp"
#include "core/report_formatter.hpp"
#include "core/text_utils.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace md::ui {

namespace {

void copy_to_buf(std::array<char, 1024>& dst, std::string_view src) noexcept {
    dst.fill('\0');
    const std::size_t n = (std::min)(src.size(), dst.size() - 1u);
    if (n > 0) {
        std::memcpy(dst.data(), src.data(), n);
    }
    dst[n] = '\0';
}

const char* severity_label(Severity s, const Strings& tr) noexcept {
    switch (s) {
        case Severity::Error:   return tr.sev_error;
        case Severity::Warning: return tr.sev_warning;
        case Severity::Info:    return tr.sev_info;
        case Severity::Ok:      return tr.sev_ok;
    }
    return tr.sev_info;
}

const char* category_label(Category c, const Strings& tr) noexcept {
    switch (c) {
        case Category::Paths:    return tr.cat_paths;
        case Category::Mods:     return tr.cat_mods;
        case Category::Settings: return tr.cat_settings;
        case Category::Logs:     return tr.cat_logs;
        case Category::System:   return tr.cat_system;
    }
    return tr.cat_paths;
}

bool passes_filter(Severity sev, SeverityFilter filter) noexcept {
    switch (filter) {
        case SeverityFilter::All:     return true;
        case SeverityFilter::Error:   return sev == Severity::Error;
        case SeverityFilter::Warning: return sev == Severity::Warning;
        case SeverityFilter::Info:    return sev == Severity::Info;
        case SeverityFilter::Ok:      return sev == Severity::Ok;
    }
    return true;
}

void draw_pill(const char* text, ImVec4 color, bool filled_strong = false) {
    const ImVec2 pad(8.0f, 3.0f);
    const ImVec2 text_size = ImGui::CalcTextSize(text);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(text_size.x + pad.x * 2.0f, text_size.y + pad.y * 2.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImVec4 bg = color;
    bg.w = filled_strong ? 0.24f : 0.14f;
    ImVec4 border = color;
    border.w = filled_strong ? 0.65f : 0.40f;

    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::ColorConvertFloat4ToU32(bg), 6.0f);
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::ColorConvertFloat4ToU32(border), 6.0f, 0, 1.0f);
    dl->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y), ImGui::ColorConvertFloat4ToU32(color), text);
    ImGui::Dummy(size);
}

} // namespace

DoctorUi::DoctorUi(HWND hwnd, ImFont* bold_font)
    : hwnd_(hwnd),
      bold_font_(bold_font),
      sanitizer_(ReportSanitizer::detect_system_context()) {
    const DiagnosticPaths defaults = discover_default_paths();
    sync_buffers_from_paths(defaults);
}

DoctorUi::~DoctorUi() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void DoctorUi::sync_buffers_from_paths(const DiagnosticPaths& paths) {
    copy_to_buf(gta_buf_, path_to_utf8(paths.gta_dir));
    copy_to_buf(settings_buf_, path_to_utf8(paths.settings_xml));
    copy_to_buf(multiplayer_buf_, path_to_utf8(paths.multiplayer_dir));
    gta_discovery_source_ = paths.gta_discovery_source;
}

DiagnosticPaths DoctorUi::build_paths_from_buffers() const {
    DiagnosticPaths p;
    p.gta_dir = utf8_to_path(trim_ascii(gta_buf_.data()));
    p.settings_xml = utf8_to_path(trim_ascii(settings_buf_.data()));
    p.multiplayer_dir = utf8_to_path(trim_ascii(multiplayer_buf_.data()));
    p.gta_discovery_source = gta_discovery_source_;
    return p;
}

void DoctorUi::start_diagnostics_async() {
    if (scanning_.load()) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    const DiagnosticPaths paths = build_paths_from_buffers();
    scanning_.store(true);
    result_ready_.store(false);
    worker_ = std::thread([this, paths]() {
        DiagnosticReport rep = run_full_diagnostics(paths);
        {
            std::lock_guard<std::mutex> lock(result_mutex_);
            pending_report_ = std::move(rep);
        }
        result_ready_.store(true);
        scanning_.store(false);
    });
}

void DoctorUi::poll_async_diagnostics() {
    if (!result_ready_.load()) {
        return;
    }
    std::optional<DiagnosticReport> finished;
    {
        std::lock_guard<std::mutex> lock(result_mutex_);
        finished = std::move(pending_report_);
        pending_report_.reset();
    }
    result_ready_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    if (finished.has_value()) {
        report_ = std::move(finished);
        expanded_cards_.assign(report_->findings.size(), false);
        for (std::size_t i = 0; i < report_->findings.size(); ++i) {
            const Severity s = report_->findings[i].severity;
            expanded_cards_[i] = (s == Severity::Error || s == Severity::Warning);
        }
        set_toast(get_strings(lang_).status_scan_done, palette().sev_ok);
    }
}

void DoctorUi::set_toast(std::string msg, ImVec4 color) {
    toast_msg_ = std::move(msg);
    toast_color_ = color;
    toast_expire_time_ = ImGui::GetTime() + 4.5;
}

void DoctorUi::render() {
    poll_async_diagnostics();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);

    constexpr ImGuiWindowFlags kRootFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("MajesticDoctorRoot", nullptr, kRootFlags);

    render_header();
    ImGui::Spacing();
    render_paths_panel();
    ImGui::Spacing();

    const float bottom_bar_h = ImGui::GetFrameHeightWithSpacing() + 26.0f;
    render_results_panel(bottom_bar_h);
    render_bottom_bar();

    ImGui::End();
}

void DoctorUi::render_header() {
    const auto& tr = get_strings(lang_);
    const auto& pal = palette();
    const float line_h = ImGui::GetTextLineHeight();
    const float badge_size = line_h * 2.1f;

    const ImVec2 start_pos = ImGui::GetCursorScreenPos();
    draw_app_logo_badge(ImGui::GetWindowDrawList(), start_pos, badge_size);
    ImGui::Dummy(ImVec2(badge_size, badge_size));

    ImGui::SameLine(0.0f, 12.0f);
    ImGui::BeginGroup();
    if (bold_font_ != nullptr) {
        ImGui::PushFont(bold_font_);
    }
    ImGui::TextUnformatted("Majestic Doctor");
    if (bold_font_ != nullptr) {
        ImGui::PopFont();
    }
    ImGui::SameLine(0.0f, 8.0f);
    ImGui::TextColored(pal.text_secondary, "v%s", MAJESTIC_DOCTOR_VERSION);
    ImGui::SameLine(0.0f, 10.0f);
    draw_pill(tr.readonly_badge, pal.sev_ok, false);
    ImGui::TextColored(pal.text_secondary, "%s", tr.app_subtitle);
    ImGui::EndGroup();

    // Right-aligned RU / EN segmented toggle
    const float toggle_w = 104.0f;
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - toggle_w);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

    auto lang_button = [&](const char* label, Language target) {
        const bool active = (lang_ == target);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accent_hover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accent_active);
        }
        if (ImGui::Button(label, ImVec2(48.0f, 0.0f))) {
            lang_ = target;
        }
        if (active) {
            ImGui::PopStyleColor(3);
        }
    };
    lang_button("RU", Language::Ru);
    ImGui::SameLine();
    lang_button("EN", Language::En);
    ImGui::PopStyleVar();
    ImGui::EndGroup();
}

void DoctorUi::render_paths_panel() {
    const auto& tr = get_strings(lang_);
    const auto& pal = palette();
    const bool is_scanning = scanning_.load();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.bg_surface);
    ImGui::BeginChild(
        "PathsPanel",
        ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY,
        ImGuiWindowFlags_NoScrollbar);

    const float label_col_w = 128.0f;
    const float browse_w = 105.0f;
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float input_w = (std::max)(160.0f, avail_w - label_col_w - browse_w - 22.0f);

    auto path_row = [&](const char* id, const char* label, std::array<char, 1024>& buf, auto&& on_browse) {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(pal.text_secondary, "%s", label);
        ImGui::SameLine(label_col_w);
        ImGui::SetNextItemWidth(input_w);
        ImGui::BeginDisabled(is_scanning);
        ImGui::InputText("##path", buf.data(), buf.size());
        ImGui::SameLine();
        if (ImGui::Button(tr.browse_btn, ImVec2(browse_w, 0.0f))) {
            on_browse();
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    };

    path_row("gta", tr.gta_label, gta_buf_, [&]() {
        const auto picked = pick_folder_dialog(hwnd_, tr.dialog_pick_gta, utf8_to_path(gta_buf_.data()));
        if (picked.has_value()) {
            copy_to_buf(gta_buf_, path_to_utf8(*picked));
            gta_discovery_source_ = "Manual";
        }
    });

    path_row("settings", tr.settings_label, settings_buf_, [&]() {
        const auto picked = pick_xml_file_dialog(hwnd_, tr.dialog_pick_settings, utf8_to_path(settings_buf_.data()));
        if (picked.has_value()) {
            copy_to_buf(settings_buf_, path_to_utf8(*picked));
        }
    });

    path_row("multiplayer", tr.multiplayer_label, multiplayer_buf_, [&]() {
        const auto picked = pick_folder_dialog(
            hwnd_, tr.dialog_pick_multiplayer, utf8_to_path(multiplayer_buf_.data()));
        if (picked.has_value()) {
            copy_to_buf(multiplayer_buf_, path_to_utf8(*picked));
        }
    });

    ImGui::Spacing();

    // Action row: primary Run Diagnostics button + Auto-Detect button
    ImGui::BeginDisabled(is_scanning);
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accent_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accent_active);
    if (bold_font_ != nullptr) {
        ImGui::PushFont(bold_font_);
    }
    const char* run_label = is_scanning ? tr.scanning_btn : tr.run_btn;
    if (ImGui::Button(run_label, ImVec2(240.0f, 36.0f))) {
        start_diagnostics_async();
    }
    if (bold_font_ != nullptr) {
        ImGui::PopFont();
    }
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    if (ImGui::Button(tr.autodetect_btn, ImVec2(125.0f, 36.0f))) {
        const DiagnosticPaths discovered = discover_default_paths();
        sync_buffers_from_paths(discovered);
        set_toast(tr.status_autodetected, pal.sev_info);
    }
    ImGui::EndDisabled();

    // Live toast feedback on the right of the action row
    if (!toast_msg_.empty() && ImGui::GetTime() < toast_expire_time_) {
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(toast_color_, "%s", toast_msg_.c_str());
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DoctorUi::render_results_panel(float bottom_bar_height) {
    const auto& tr = get_strings(lang_);
    const auto& pal = palette();

    const float avail_h = (std::max)(180.0f, ImGui::GetContentRegionAvail().y - bottom_bar_height);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.bg_surface);
    ImGui::BeginChild("ResultsOuter", ImVec2(0.0f, avail_h), ImGuiChildFlags_Border);

    if (!report_.has_value()) {
        // Welcome empty state
        const float top_pad = (std::max)(24.0f, avail_h * 0.25f);
        ImGui::Dummy(ImVec2(0.0f, top_pad));
        ImGui::Indent(24.0f);
        if (bold_font_ != nullptr) {
            ImGui::PushFont(bold_font_);
        }
        ImGui::TextColored(pal.text_primary, "%s", tr.welcome_title);
        if (bold_font_ != nullptr) {
            ImGui::PopFont();
        }
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x - 24.0f);
        ImGui::TextColored(pal.text_secondary, "%s", tr.welcome_body);
        ImGui::PopTextWrapPos();
        ImGui::Unindent(24.0f);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return;
    }

    const DiagnosticReport& rep = *report_;
    const std::size_t n_err = rep.count_severity(Severity::Error);
    const std::size_t n_warn = rep.count_severity(Severity::Warning);
    const std::size_t n_info = rep.count_severity(Severity::Info);
    const std::size_t n_ok = rep.count_severity(Severity::Ok);

    // Summary counters + clickable severity filters
    auto filter_chip = [&](const char* label, std::size_t count, SeverityFilter target, ImVec4 col, bool show_count) {
        const bool selected = (filter_ == target);
        ImVec4 bg = selected ? ImVec4(col.x, col.y, col.z, 0.28f) : pal.bg_card;
        ImVec4 hov = ImVec4(col.x, col.y, col.z, 0.36f);
        ImVec4 border = selected ? col : pal.border;

        ImGui::PushStyleColor(ImGuiCol_Button, bg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hov);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, hov);
        ImGui::PushStyleColor(ImGuiCol_Border, border);
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? pal.text_primary : col);

        std::array<char, 96> buf{};
        if (show_count) {
            std::snprintf(buf.data(), buf.size(), "%s: %zu", label, count);
        } else {
            std::snprintf(buf.data(), buf.size(), "%s (%zu)", label, rep.findings.size());
        }
        if (ImGui::Button(buf.data())) {
            filter_ = target;
        }
        ImGui::PopStyleColor(5);
    };

    filter_chip(tr.filter_all, rep.findings.size(), SeverityFilter::All, pal.text_primary, false);
    ImGui::SameLine();
    filter_chip(tr.summary_errors, n_err, SeverityFilter::Error, pal.sev_error, true);
    ImGui::SameLine();
    filter_chip(tr.summary_warnings, n_warn, SeverityFilter::Warning, pal.sev_warning, true);
    ImGui::SameLine();
    filter_chip(tr.summary_info, n_info, SeverityFilter::Info, pal.sev_info, true);
    ImGui::SameLine();
    filter_chip(tr.summary_ok, n_ok, SeverityFilter::Ok, pal.sev_ok, true);

    // Expand / Collapse all on right side
    const float btn_pair_w = 235.0f;
    if (ImGui::GetContentRegionAvail().x > btn_pair_w + 20.0f) {
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - btn_pair_w);
    }
    if (ImGui::SmallButton(tr.expand_all)) {
        std::fill(expanded_cards_.begin(), expanded_cards_.end(), true);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(tr.collapse_all)) {
        std::fill(expanded_cards_.begin(), expanded_cards_.end(), false);
    }

    // Compact system telemetry line
    if (rep.system.gpu.detected || rep.system.total_ram_bytes > 0) {
        ImGui::Spacing();
        std::string sys_line;
        if (rep.system.gpu.detected) {
            sys_line += rep.system.gpu.name + " (" + format_bytes_gb(rep.system.gpu.dedicated_vram_bytes) + " VRAM)";
        }
        if (rep.system.total_ram_bytes > 0) {
            if (!sys_line.empty()) sys_line += "  |  ";
            sys_line += "RAM " + format_bytes_gb(rep.system.total_ram_bytes);
        }
        if (!rep.system.windows_version.empty()) {
            if (!sys_line.empty()) sys_line += "  |  ";
            sys_line += rep.system.windows_version;
        }
        ImGui::TextColored(pal.text_secondary, "%s", sys_line.c_str());
    }

    ImGui::Separator();
    ImGui::Spacing();

    // Scrollable finding cards list
    ImGui::BeginChild("FindingsScroll", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
    std::size_t visible_count = 0;
    for (std::size_t i = 0; i < rep.findings.size(); ++i) {
        if (!passes_filter(rep.findings[i].severity, filter_)) {
            continue;
        }
        ++visible_count;
        render_finding_card(i, rep.findings[i]);
        ImGui::Spacing();
    }
    if (visible_count == 0) {
        ImGui::TextColored(pal.text_secondary, "%s", tr.no_matches);
    }
    ImGui::EndChild();

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void DoctorUi::render_finding_card(std::size_t idx, const Finding& finding) {
    const auto& tr = get_strings(lang_);
    const auto& pal = palette();
    const ImVec4 sev_col = severity_color(finding.severity);
    bool is_open = (idx < expanded_cards_.size()) ? expanded_cards_[idx] : false;

    ImGui::PushID(static_cast<int>(idx));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.bg_card);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 10.0f));

    ImGui::BeginChild(
        "Card",
        ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY,
        ImGuiWindowFlags_NoScrollbar);

    // Draw colored left severity accent stripe on card border
    const ImVec2 win_pos = ImGui::GetWindowPos();
    const ImVec2 win_size = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddRectFilled(
        win_pos,
        ImVec2(win_pos.x + 4.0f, win_pos.y + win_size.y),
        ImGui::ColorConvertFloat4ToU32(sev_col),
        4.0f,
        ImDrawFlags_RoundCornersLeft);

    // Clickable card header row
    draw_pill(severity_label(finding.severity, tr), sev_col, true);
    ImGui::SameLine(0.0f, 8.0f);
    draw_pill(category_label(finding.category, tr), pal.text_secondary, false);
    ImGui::SameLine(0.0f, 10.0f);

    if (bold_font_ != nullptr) {
        ImGui::PushFont(bold_font_);
    }
    const std::string& title = finding.title.get(lang_);
    const std::string header_label = std::string(is_open ? "v  " : ">  ") + title;
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1, 1, 1, 0.05f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1, 1, 1, 0.09f));
    if (ImGui::Selectable(header_label.c_str(), false, ImGuiSelectableFlags_None)) {
        is_open = !is_open;
        if (idx < expanded_cards_.size()) {
            expanded_cards_[idx] = is_open;
        }
    }
    ImGui::PopStyleColor(3);
    if (bold_font_ != nullptr) {
        ImGui::PopFont();
    }

    if (is_open) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextColored(pal.text_secondary, "%s:", tr.details_label);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(finding.details.get(lang_).c_str());
        ImGui::PopTextWrapPos();

        const std::string& fix = finding.fix_steps.get(lang_);
        if (!fix.empty()) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.067f, 0.082f, 0.114f, 1.0f));
            ImGui::BeginChild(
                "FixBox",
                ImVec2(0.0f, 0.0f),
                ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar);
            ImGui::TextColored(sev_col, "%s:", tr.fix_label);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(fix.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::PopID();
}

void DoctorUi::render_bottom_bar() {
    const auto& tr = get_strings(lang_);
    const auto& pal = palette();
    const bool has_report = report_.has_value();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginDisabled(!has_report);
    if (ImGui::Button(tr.copy_report_btn)) {
        const std::string md_text = format_diagnostic_report_markdown(*report_, lang_, sanitizer_);
        if (copy_utf8_to_clipboard(hwnd_, md_text)) {
            set_toast(tr.status_copied, pal.sev_ok);
        } else {
            set_toast(tr.status_copy_failed, pal.sev_error);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr.save_txt_btn)) {
        const std::string md_text = format_diagnostic_report_markdown(*report_, lang_, sanitizer_);
        const auto outcome = save_text_report_dialog(
            hwnd_, tr.dialog_save_report, "Majestic_Doctor_Report.txt", md_text);
        if (!outcome.cancelled) {
            if (outcome.ok) {
                set_toast(std::string(tr.status_saved) + path_to_utf8(outcome.saved_path.filename()), pal.sev_ok);
            } else {
                set_toast(tr.status_save_failed, pal.sev_error);
            }
        }
    }
    ImGui::EndDisabled();

    ImGui::SameLine(0.0f, 16.0f);
    if (ImGui::Button(tr.open_game_btn)) {
        const auto dir = utf8_to_path(trim_ascii(gta_buf_.data()));
        if (!open_folder_in_explorer(hwnd_, dir)) {
            set_toast(tr.status_folder_missing, pal.sev_warning);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr.open_logs_btn)) {
        const auto mp_dir = utf8_to_path(trim_ascii(multiplayer_buf_.data()));
        const auto logs_dir = mp_dir / L"logs";
        std::error_code ec;
        const auto target = (std::filesystem::is_directory(logs_dir, ec) && !ec) ? logs_dir : mp_dir;
        if (!open_folder_in_explorer(hwnd_, target)) {
            set_toast(tr.status_folder_missing, pal.sev_warning);
        }
    }
}

} // namespace md::ui
