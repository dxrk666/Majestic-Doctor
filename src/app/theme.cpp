#include "app/theme.hpp"

namespace md::ui {

const ThemePalette& palette() noexcept {
    static const ThemePalette kPalette{};
    return kPalette;
}

void apply_majestic_studio_theme(float dpi_scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    const auto& p = palette();

    style.WindowPadding     = ImVec2(16.0f, 14.0f);
    style.FramePadding      = ImVec2(10.0f, 7.0f);
    style.CellPadding       = ImVec2(8.0f, 6.0f);
    style.ItemSpacing       = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 6.0f);
    style.ScrollbarSize     = 12.0f;
    style.GrabMinSize       = 10.0f;

    style.WindowBorderSize  = 0.0f;
    style.ChildBorderSize   = 1.0f;
    style.PopupBorderSize   = 1.0f;
    style.FrameBorderSize   = 1.0f;

    style.WindowRounding    = 0.0f;
    style.ChildRounding     = 10.0f;
    style.FrameRounding     = 7.0f;
    style.PopupRounding     = 8.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding      = 6.0f;
    style.TabRounding       = 6.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                 = p.text_primary;
    c[ImGuiCol_TextDisabled]         = p.text_secondary;
    c[ImGuiCol_WindowBg]             = p.bg_canvas;
    c[ImGuiCol_ChildBg]              = p.bg_surface;
    c[ImGuiCol_PopupBg]              = p.bg_card;
    c[ImGuiCol_Border]               = p.border;
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = p.bg_input;
    c[ImGuiCol_FrameBgHovered]       = p.bg_card_hover;
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.15f, 0.18f, 0.25f, 1.00f);
    c[ImGuiCol_TitleBg]              = p.bg_canvas;
    c[ImGuiCol_TitleBgActive]        = p.bg_surface;
    c[ImGuiCol_MenuBarBg]            = p.bg_surface;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.05f, 0.06f, 0.08f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.24f, 0.28f, 0.37f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.35f, 0.40f, 0.52f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive]  = p.accent;
    c[ImGuiCol_CheckMark]            = p.accent;
    c[ImGuiCol_SliderGrab]           = p.accent;
    c[ImGuiCol_SliderGrabActive]     = p.accent_hover;
    c[ImGuiCol_Button]               = ImVec4(0.145f, 0.173f, 0.239f, 1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.200f, 0.239f, 0.325f, 1.00f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.118f, 0.141f, 0.196f, 1.00f);
    c[ImGuiCol_Header]               = p.bg_card;
    c[ImGuiCol_HeaderHovered]        = p.bg_card_hover;
    c[ImGuiCol_HeaderActive]         = ImVec4(0.16f, 0.19f, 0.27f, 1.00f);
    c[ImGuiCol_Separator]            = p.border;
    c[ImGuiCol_SeparatorHovered]     = p.accent;
    c[ImGuiCol_SeparatorActive]      = p.accent_hover;
    c[ImGuiCol_TextSelectedBg]       = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.35f);

    if (dpi_scale > 0.5f && dpi_scale <= 4.0f) {
        style.ScaleAllSizes(dpi_scale);
    }
}

ImVec4 severity_color(Severity sev) noexcept {
    const auto& p = palette();
    switch (sev) {
        case Severity::Error:   return p.sev_error;
        case Severity::Warning: return p.sev_warning;
        case Severity::Info:    return p.sev_info;
        case Severity::Ok:      return p.sev_ok;
    }
    return p.sev_info;
}

ImU32 severity_color_u32(Severity sev, float alpha) noexcept {
    ImVec4 col = severity_color(sev);
    col.w = alpha;
    return ImGui::ColorConvertFloat4ToU32(col);
}

void draw_app_logo_badge(ImDrawList* dl, ImVec2 top_left, float size) {
    if (dl == nullptr) {
        return;
    }
    const float x = top_left.x;
    const float y = top_left.y;
    const float s = size;

    // Stylized mini graphite shield matching assets/majestic_doctor.ico
    const ImVec2 left_half[5] = {
        {x + s * 0.50f, y + s * 0.08f},
        {x + s * 0.14f, y + s * 0.17f},
        {x + s * 0.16f, y + s * 0.54f},
        {x + s * 0.30f, y + s * 0.78f},
        {x + s * 0.50f, y + s * 0.92f},
    };
    const ImVec2 right_half[5] = {
        {x + s * 0.50f, y + s * 0.08f},
        {x + s * 0.86f, y + s * 0.17f},
        {x + s * 0.84f, y + s * 0.54f},
        {x + s * 0.70f, y + s * 0.78f},
        {x + s * 0.50f, y + s * 0.92f},
    };
    const ImVec2 outline[8] = {
        {x + s * 0.50f, y + s * 0.08f},
        {x + s * 0.86f, y + s * 0.17f},
        {x + s * 0.84f, y + s * 0.54f},
        {x + s * 0.70f, y + s * 0.78f},
        {x + s * 0.50f, y + s * 0.92f},
        {x + s * 0.30f, y + s * 0.78f},
        {x + s * 0.16f, y + s * 0.54f},
        {x + s * 0.14f, y + s * 0.17f},
    };

    const ImVec2 inner_groove[8] = {
        {x + s * 0.50f, y + s * 0.14f},
        {x + s * 0.80f, y + s * 0.22f},
        {x + s * 0.78f, y + s * 0.53f},
        {x + s * 0.66f, y + s * 0.74f},
        {x + s * 0.50f, y + s * 0.86f},
        {x + s * 0.34f, y + s * 0.74f},
        {x + s * 0.22f, y + s * 0.53f},
        {x + s * 0.20f, y + s * 0.22f},
    };
    const ImVec2 top_rim[3] = {
        {x + s * 0.14f, y + s * 0.17f},
        {x + s * 0.50f, y + s * 0.08f},
        {x + s * 0.86f, y + s * 0.17f},
    };

    dl->AddConvexPolyFilled(left_half, 5, IM_COL32(0x24, 0x26, 0x2C, 255));
    dl->AddConvexPolyFilled(right_half, 5, IM_COL32(0x1A, 0x1C, 0x21, 255));
    dl->AddPolyline(inner_groove, 8, IM_COL32(0x11, 0x13, 0x17, 230), ImDrawFlags_Closed, 1.3f);
    dl->AddPolyline(outline, 8, IM_COL32(0x2E, 0x31, 0x38, 255), ImDrawFlags_Closed, 2.0f);
    dl->AddPolyline(top_rim, 3, IM_COL32(0x3E, 0x42, 0x4B, 255), ImDrawFlags_None, 1.3f);

    // Neon crimson ECG pulse waveform across the shield
    const ImVec2 ecg[10] = {
        {x + s * 0.04f, y + s * 0.53f},
        {x + s * 0.23f, y + s * 0.53f},
        {x + s * 0.29f, y + s * 0.45f},
        {x + s * 0.35f, y + s * 0.53f},
        {x + s * 0.41f, y + s * 0.61f},
        {x + s * 0.52f, y + s * 0.25f},
        {x + s * 0.59f, y + s * 0.75f},
        {x + s * 0.66f, y + s * 0.42f},
        {x + s * 0.72f, y + s * 0.53f},
        {x + s * 0.96f, y + s * 0.53f},
    };
    dl->AddPolyline(ecg, 10, IM_COL32(0xFF, 0x1E, 0x56, 85), ImDrawFlags_None, 4.6f);
    dl->AddPolyline(ecg, 10, IM_COL32(0xFF, 0x1E, 0x56, 255), ImDrawFlags_None, 2.0f);
    dl->AddPolyline(ecg + 3, 5, IM_COL32(0xFF, 0x85, 0xA6, 220), ImDrawFlags_None, 1.0f);
}

} // namespace md::ui
