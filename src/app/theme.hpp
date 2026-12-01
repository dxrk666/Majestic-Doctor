#pragma once

#include "core/types.hpp"

#include "imgui.h"

namespace md::ui {

struct ThemePalette {
    ImVec4 bg_canvas       = ImVec4(0.051f, 0.059f, 0.078f, 1.00f); // #0D0F14
    ImVec4 bg_surface      = ImVec4(0.078f, 0.094f, 0.129f, 1.00f); // #141821
    ImVec4 bg_card         = ImVec4(0.102f, 0.122f, 0.169f, 1.00f); // #1A1F2B
    ImVec4 bg_card_hover   = ImVec4(0.129f, 0.153f, 0.212f, 1.00f); // #212736
    ImVec4 bg_input        = ImVec4(0.063f, 0.075f, 0.102f, 1.00f); // #10131A
    ImVec4 border          = ImVec4(0.165f, 0.196f, 0.267f, 1.00f); // #2A3244
    ImVec4 text_primary    = ImVec4(0.941f, 0.953f, 0.976f, 1.00f); // #F0F3F9
    ImVec4 text_secondary  = ImVec4(0.600f, 0.647f, 0.741f, 1.00f); // #99A5BD
    ImVec4 accent          = ImVec4(0.910f, 0.110f, 0.353f, 1.00f); // #E81C5A Majestic Crimson
    ImVec4 accent_hover    = ImVec4(1.000f, 0.188f, 0.431f, 1.00f); // #FF306E
    ImVec4 accent_active   = ImVec4(0.769f, 0.078f, 0.286f, 1.00f); // #C41449

    ImVec4 sev_error       = ImVec4(0.957f, 0.247f, 0.369f, 1.00f); // #F43F5E
    ImVec4 sev_warning     = ImVec4(0.961f, 0.620f, 0.043f, 1.00f); // #F59E0B
    ImVec4 sev_info        = ImVec4(0.220f, 0.741f, 0.973f, 1.00f); // #38BDF8
    ImVec4 sev_ok          = ImVec4(0.063f, 0.725f, 0.506f, 1.00f); // #10B981
};

[[nodiscard]] const ThemePalette& palette() noexcept;
void apply_majestic_studio_theme(float dpi_scale);
[[nodiscard]] ImVec4 severity_color(Severity sev) noexcept;
[[nodiscard]] ImU32 severity_color_u32(Severity sev, float alpha = 1.0f) noexcept;
void draw_app_logo_badge(ImDrawList* dl, ImVec2 top_left, float size);

} // namespace md::ui
