#pragma once

#include <imgui.h>

namespace core::ui::theme
{

    inline constexpr ImU32 windowBg = IM_COL32(15, 16, 19, 255);
    inline constexpr ImU32 sidebarBg = IM_COL32(20, 21, 25, 255);
    inline constexpr ImU32 panelBg = IM_COL32(25, 26, 31, 255);
    inline constexpr ImU32 frameBg = IM_COL32(34, 36, 43, 255);
    inline constexpr ImU32 frameHovered = IM_COL32(44, 46, 55, 255);
    inline constexpr ImU32 border = IM_COL32(49, 51, 60, 255);
    inline constexpr ImU32 accent = IM_COL32(226, 43, 71, 255);
    inline constexpr ImU32 accentHovered = IM_COL32(255, 81, 104, 255);
    inline constexpr ImU32 accentActive = IM_COL32(179, 18, 43, 255);
    inline constexpr ImU32 accentDark = IM_COL32(142, 14, 34, 255);
    inline constexpr ImU32 text = IM_COL32(243, 244, 248, 255);
    inline constexpr ImU32 textMuted = IM_COL32(190, 192, 203, 255);
    inline constexpr ImU32 textDisabled = IM_COL32(164, 167, 181, 255);
    inline constexpr ImU32 success = IM_COL32(46, 204, 113, 255);
    inline constexpr ImU32 warning = IM_COL32(241, 196, 15, 255);

    inline constexpr float smallFontSize = 14.0f;
    inline constexpr float baseFontSize = 16.0f;
    inline constexpr float titleFontSize = 19.0f;
    inline constexpr float sectionFontSize = 27.0f;
    inline constexpr float logoFontSize = 32.0f;

    inline ImFont* headingFont = nullptr;
    void apply();
    void loadFonts();

    ImU32 withAlpha(ImU32 color, float alpha);
    ImU32 lerp(ImU32 from, ImU32 to, float t);

} // namespace core::ui::theme
