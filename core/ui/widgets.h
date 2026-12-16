#pragma once

#include "core/config/config.h"
#include "core/config/hotkey.h"

#include <imgui.h>

#include <cstdint>
#include <span>

namespace core::ui
{

    float animate(ImGuiID id, float target, float speed = 14.0f);

    bool toggle(const char* label, bool* value);
    bool toggle(const char* label, Field<bool>& field);
    bool switchButton(const char* id, bool* value);

    bool sliderFloat(const char* label, float* value, float min, float max,
                     const char* format = "%.2f");
    bool sliderFloat(const char* label, Field<float>& field, float min, float max,
                     const char* format = "%.2f");
    bool sliderInt(const char* label, int* value, int min, int max, const char* format = "%d");
    bool sliderInt(const char* label, Field<int>& field, int min, int max,
                   const char* format = "%d");

    bool combo(const char* label, Field<int>& field, std::span<const char* const> items);
    bool hotkey(const char* label, HotkeyField& field);
    bool accentButton(const char* label, const ImVec2& size = {0.0f, 0.0f});
    // Full-width button with the hotkey that triggers the same action beside it.
    bool actionButton(const char* label, HotkeyField& hotkey);
    bool colorEdit(const char* label, Field<std::uint32_t>& field);
    void helpMarker(const char* text);

    bool navButton(const char* icon, const char* label, bool selected, bool danger = false,
                   int badge = 0, float height = 50.0f);

    // Call endPanel() even when this returns false.
    bool beginPanel(const char* title, float width, Field<bool>* enabled = nullptr,
                    HotkeyField* hotkey = nullptr, const char* description = nullptr);
    void endPanel();

} // namespace core::ui
