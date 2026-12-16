#pragma once

#include <Windows.h>

#include <filesystem>
#include <functional>

namespace core::render
{

    // Hooks DXGI Present for the given window; onFrame runs between ImGui::NewFrame and
    // ImGui::Render.
    bool initialize(HWND window, const std::filesystem::path& iniFile,
                    std::function<void()> onFrame);

    // Call only after hooks are disabled and idle.
    void shutdown();

} // namespace core::render
