#pragma once

#include <Windows.h>

#include <filesystem>
#include <functional>

namespace core
{

    struct Options
    {
        HWND window = nullptr;
        std::filesystem::path directory;
        std::function<void()> registerFeatures;
    };

    HWND waitForWindow(const wchar_t* className);

    bool initialize(const Options& options);

    // Starts running features on the game thread; call once the SDK is usable.
    void startGameTick();

    void requestUnload();
    void waitForUnloadRequest();

    // Returns false when code may still be executing in hooks; the module must then stay loaded.
    bool shutdown();

} // namespace core
